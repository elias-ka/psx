# Design

## Context

See `proposal.md` — Why, for the measured numbers. The constraints that shape
the approach:

- `machine_step` currently calls eleven device entry points per instruction:
  `cpu_step`, `dma_run_pending`, `gpu_step`, `raise_timer_interrupts`,
  `sync_gpu_irq`, `sio0_step`, `dma_tick`, `spu_step`, `cdrom_step`,
  `sync_cdrom_irq`, `interrupts_update_cpu`. `timers_step` runs a three-channel
  loop and, in the common case, calls `timer_tick` once per channel per
  instruction.
- `cpu_step` dispatches through `PRIMARY[64]`, a table of function pointers, so
  no opcode body can be inlined and every instruction pays an indirect call.
- The configured build tree had every `CMAKE_*_FLAGS*` variable empty, so the
  emulator was compiled at `/Od` without `NDEBUG`. A fresh configure produces
  `/O2 /Ob2 /DNDEBUG`.
- `frontend_sdl.cpp` converts the display with one `gpu_display_pixel` call per
  output pixel, and trims an over-full audio queue with
  `SDL_ClearAudioStream`.
- Host pacing is already coherent: the field deadline
  (`frontend_pace(frame_start + gpu_field_duration_ns())`) is longer than the
  60 Hz vsync period for both NTSC (16.71 ms) and PAL (20.09 ms), so it is the
  effective clock and vsync only bounds it. Pacing is therefore not part of this
  change; the bounded audio queue absorbs the ~0.3% NTSC drift.
- Timing references that must survive: `ps1_docs/system/dmachannels.md`,
  `ps1_docs/gpu/timings.md`, and `ps1_docs/cpu/cpuspecifications.md` (load
  delay). Cycle accuracy remains a non-goal; the device batch constant is the
  accuracy knob.

## Goals / Non-Goals

**Goals:**

- Reach at least 34 M emulated cycles per second on the reference machine, and
  finish five seconds of emulated audio in 6.5 s of wall time.
- Remove the two structural per-instruction costs: the device fan-out and the
  function-pointer dispatch.
- Make audio trimming continuous enough that the host never inserts a
  discontinuity of its own.
- Keep every existing functional test green.

**Non-Goals:**

- A JIT or block compiler, multithreaded devices, GPU-accelerated rendering, or
  cycle-accurate device timing.
- Changing emulated behaviour. This is a performance change; any functional
  difference is a bug.
- Reworking the pacing model.

## Decisions

### Release flags are part of the preset, not the cache

`CMakePresets.json` sets `CMAKE_CXX_FLAGS_RELEASE`, `CMAKE_C_FLAGS_RELEASE`, and
`CMAKE_EXE_LINKER_FLAGS_RELEASE` explicitly to `/O2 /Ob2 /DNDEBUG` (and
`/GL` / `/LTCG` for link-time optimization) instead of relying on CMake's
per-generator defaults. A CMake cache keeps a variable that was once set, so a
tree configured with empty flags stays broken through every reconfigure; putting
the values in the preset makes a plain `cmake --preset x64-windows` heal it
without deleting the tree.

Link-time optimization is separate from the optimization level so it can be
dropped later without losing `/O2`.

Alternative rejected: `CMAKE_INTERPROCEDURAL_OPTIMIZATION` plus the default
flags. It still inherits whatever the cache holds for `/O2`, which is exactly the
failure that produced this change.

### Cycle batching for the timer state machines

`Machine` gains two counters:

```c
// in Machine
u32 device_cycles;        // cycles the timers have not consumed yet
u32 device_hblank_ticks;  // hblank events owed to them
```

`machine_step` still runs the CPU and every device except the timers on
instruction time, and still returns the CPU's cycle count. The timers run when
the accumulated cycles reach `MACHINE_DEVICE_BATCH_CYCLES` (32):

```
machine_step:
  cycles = cpu_step(...)
  dma_run_pending(...)              // starts are still immediate
  gpu_step(cycles)                  // frame_ready and hblank edges stay exact
  device_cycles += cycles
  if device_cycles >= 32:
      raise_timer_interrupts(device_cycles, owed hblank ticks)
      device_cycles = 0
  sio0_step / dma_tick / spu_step / cdrom_step / irq sync   // per instruction
  return cycles
```

The batching started wider — the GPU, SIO0, DMA tick, SPU, and CD-ROM were all
planned to ride the boundary. Two of the existing `psx2_test` machine tests
reject that: *machine cycles match the ntsc field* needs `frame_ready` on the
exact cycle, and *init acknowledges first* needs a CD-ROM command processed on
the next step. Both devices are cheap per instruction (a multiply-add and a
branch chain respectively), so they stay on instruction time and the batch is
scoped to the one device that actually costs: the three timer state machines.

Rationale: 32 CPU cycles is ~0.95 us, far below anything the ROMs assert and
well under a single SPU sample (768 cycles) or scanline (2152.5). The timers
still receive the exact total cycles and hblank events they are owed, so no
counter drifts; only the granularity of a timer tick changes, which bounds
timer interrupt latency at 32 cycles.

Data: two `u32`s in `Machine`, no allocation, no ownership change.

Measured: batching the timers alone moved the audio harness from 0.78x to 0.86x
real time, so the rest of the per-step fan-out — not the timers — is the larger
cost, and the dispatch work below carries the bigger share.
Alternatives rejected: a per-device deadline scheduler (more accurate, much more
code); batching every device (breaks the two machine tests above and buys ~10%).

### Switch-based opcode dispatch

`execute` becomes a `switch (inst >> 26)` whose arms call the existing handlers,
with a nested `switch (f.funct)` for SPECIAL. Handlers stay separate functions
but are declared `static inline` so the optimizer can fold the small ones into
their arms. `decode_fields` stays; it is already a handful of shifts.

Rationale: a table of function pointers forces an indirect call the compiler
cannot inline or specialize. `psxe` uses the single-function switch form, which
is the shape this change moves toward.

Alternative rejected: computed goto (GCC/Clang only; MSVC is the primary
toolchain). A hot-opcode fast path before the table was considered and folded
into the switch instead, since the switch gives the same effect without two
dispatch paths.

Load-delay and exception ordering in `cpu_step` are unchanged: the pending-load
publication and `written_mask` cancellation logic move with the handlers, not
around them.

Measured: the switch alone moved 0.86x to 0.91x real time. The larger win came
from the two per-instruction fast paths that the profile pointed at once the
indirect call was gone: `dma_run_pending` iterates only the bits set in
`pending_mask` instead of looping seven channels (the empty mask is one load and
a branch), and `interrupts_update_cpu` returns without touching `CAUSE` when the
line has not changed. Together those moved 0.91x to 1.32x, which is where the
change lands. The lesson recorded for later work: on this workload the fixed
per-instruction fan-out, not opcode dispatch, was the dominant cost.

### Row-based display conversion

The presenter hoists `area.enabled`, `area.bpp24`, the row base, and the
wrap masks out of the pixel function and converts a row at a time into a
reusable 640-pixel staging row before copying it into the locked texture.
`gpu_display_pixel` stays as a wrapper over the same conversion so the GPU test
harness and the window cannot diverge.

Rationale: at 320x240 that is 76,800 calls per field, and every call re-tests the
display state.

### Slice-based audio trimming

`frontend_audio_push` replaces `SDL_ClearAudioStream` with a read-and-discard of
the oldest frames:

```
if queued > FRONTEND_AUDIO_MAX_QUEUED:
    discard = queued - FRONTEND_AUDIO_TARGET_QUEUED
    read and drop `discard` bytes into a scratch buffer
push the new frames
```

The target is one field of audio (~737 frames) and the bound is four fields, so
a trim removes at most three fields (~50 ms) and only when the emulator has
genuinely outrun the device. Prefill rises from three to four staging blocks
(~23 ms) so the first field cannot underrun.

Alternative rejected: a fade-out/fade-in around the trim. It sounds better but
needs per-sample state and crossfade timing; note it as a future refinement.

### Throughput is reported by the audio harness

`psx2_test_spu` records wall time per test and prints emulated seconds,
wall seconds, and the ratio in its summary. Two ROMs with different capture
lengths give a differential rate that excludes BIOS boot, which is how the
numbers in the proposal were measured.

Alternative rejected: a dedicated benchmark target (another binary to keep
building) and a CI timing gate (flaky on shared machines). The number is
reported, and the acceptance check is manual and documented.

## Risks / Trade-offs

- [Device updates are 32 cycles coarse] → interrupt latency grows by up to
   0.95 µs. Mitigation: the constant is named and tunable; run every suite, with
   `memory-transfer` timing assertions and the amidog suite as the canaries.
- [DMA start stays per instruction while other devices batch] → an intentional
   asymmetry; document it next to the constant so it does not look accidental.
- [Switch dispatch can perturb load-delay semantics] → the PeterLemon CPU suite,
   amidog, and the JaCzekanski TTY tests are the regression net; the dispatch
   change is independent of the batching change so failures localize.
- [LTO exposes latent ODR or undefined-behaviour issues] → keep `/O2` working
   without LTO; if LTO fails, drop the flags and record why.
- [Display conversion changes pixels] → the GPU golden-image suite compares
   output; the wrapper keeps one conversion path.
- [Trimming still leaves a small gap] → bounded to a few fields and only under
   sustained overrun; a fade is the follow-up if it is audible.
- [A user's tree may still be configured with the empty cache] → the preset now
   sets the variables, so a reconfigure repairs it; the tasks include verifying
   from a copy of the polluted cache.

## Open Questions

- Whether the batch constant should become adaptive (larger when no devices are
  active, smaller around DMA). Deferrable; 32 is conservative.
- Whether the trim should crossfade. Deferrable; slice drops are inaudible at the
  sizes involved.
