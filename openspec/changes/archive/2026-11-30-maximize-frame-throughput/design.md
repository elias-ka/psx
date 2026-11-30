# Design

## Context

See `proposal.md` - Why. The relevant current state:

- `jit_x64.cpp` emits pc/next_pc/exception/delay-slot updates and a fetch-cost
  add for every instruction, then returns through a C resolver
  (`cpu_jit_chain`) at every block boundary. Each block is entered through its
  own six-register push/pop frame.
- `CachedBlock` stores one `jit_entry`; the interpreter `step_cached_op` still
  maintains the full per-instruction state for helper ops and for the block
  path.
- `machine_run` stops the CPU at the earliest of the GPU scanline, SPU sample,
  DMA deadline, and a fixed slow-device batch (`MACHINE_DEVICE_BATCH_CYCLES`,
  currently 32).
- DMA moves data through `bus_read32`/`bus_write32` one word at a time, even
  when both endpoints are main-RAM words.
- The rasterizer walks every pixel through `SpanParams` branches for dither,
  semi-transparency, mask, and optional pixel tags.
- The SPU runs one 44.1 kHz sample tick across all 24 voices with a Gaussian
  interpolation and per-voice sweep/envelope work.
- `psx_bench` only measures PS-EXE cycle budgets; there is no reproducible
  full-machine field measurement.

## Measured baseline

The reference workload is Crash Bandicoot (USA) sideloaded after the BIOS boots,
with the scripted menu input, on the reference Windows machine:

```sh
psx_bench --path game \
  --rom "C:\Users\Elias\Downloads\Crash Bandicoot (USA)\SCUS_949.00.exe" \
  --cd "C:\Users\Elias\Downloads\Crash Bandicoot (USA)\Crash Bandicoot (USA).cue" \
  --bios roms/SCPH1001.BIN --frames 12000 --report 600 \
  --press start@3600,cross@3720,cross@7600 --shot beach.ppm
```

At commit `b32f20c` (per-op JIT bookkeeping, 32-cycle device batch):

- 12,000 fields in 79.92 s, 6.66 ms/field, 150.1 fields/s, 85.0M cycles/s.

After the block-boundary JIT prototype and the 768-cycle experimental batch:

- 12,000 fields in 70.42 s, 5.87 ms/field, 170.4 fields/s, 96.5M cycles/s.

Two 9,000-field runs on the same prototype, in 3,000-field buckets:

| Run | 0-3,000 | 3,000-6,000 | 6,000-9,000 | Total |
| --- | --- | --- | --- | --- |
| 1 | 5.89 ms / 169.8 f/s | 5.45 ms / 183.6 f/s | 5.71 ms / 175.0 f/s | 5.68 ms / 175.9 f/s |
| 2 | 6.15 ms / 162.5 f/s | 5.29 ms / 189.0 f/s | 5.67 ms / 176.5 f/s | 5.70 ms / 175.3 f/s |

The two totals agree within 0.4%, well inside the 10% repeatability bound.

The JIT after block chaining reaches 352M cycles/s on the same ALU benchmark
(13.9x the precise path, 3.9x the block interpreter). Crash Bandicoot at 9,000
fields with chaining runs 173.9 fields/s (5.75 ms/field); its frame time did not
drop because the gameplay path is no longer CPU-bound, which moves the next
batch of work to DMA, rasterization, and SPU.

Block chaining exposed one hard failure: an over-capacity compilation released
its executable span but had already published the block's chain entry, so the
generated block end could jump into a reused span. The chain entry is now
published only after the allocation and capacity checks, and the span/site
limits were raised to cover the 16,391 blocks this workload compiles.

With the 256-cycle slow-device batch, chaining, and the JIT bookkeeping changes,
the same 9,000-field run measures 5.55 ms/field and 180.0 fields/s (3,000-field
buckets: 5.46, 5.26, 5.94 ms). The 256-cycle batch keeps every device total
exact; only timer interrupt latency and timer-read staleness grow to at most
7.6 us.

## Measured results

Final numbers after the timer, raster, DMA, GTE, and JIT work:

| Workload | Before | After |
| --- | --- | --- |
| Crash, first 3,000 fields | 5.46 ms/field | 2.51-2.58 ms/field |
| Crash, 9,000 fields | 5.68-6.66 ms/field | 4.48-4.57 ms/field |
| Crash field rate | 150-176 fields/s | 218.9-223.2 fields/s |
| ALU JIT | 135M cycles/s | 294-352M cycles/s |
| Raster 4bpp textured | 77.2 Mpx/s | 93.6-98.6 Mpx/s |
| Raster 8bpp textured | 104.5 Mpx/s | 187.6-217.8 Mpx/s |
| Raster 16bpp textured | 95.7 Mpx/s | 116.1 Mpx/s |
| Raster Gouraud | 181.3 Mpx/s | 339.4-348.9 Mpx/s |
| Raster solid fill | 402.7 Mpx/s | 3009-4122 Mpx/s |

The timer service was the largest single cost: profiling the first 3,000 fields
showed `timers_step` walking every free-running tick inside a repeating compare
window, consuming 9.38 s of an 18.6 s run. Jumping to the tick before the next
compare or overflow event reduced that to 0.31 s and took the 9,000-field run
from 180 to 220+ fields/s. After that change the profile is CPU-dominated
(84%), with slow devices at 6.9%, SPU at 3.9%, and IRQ sync at 5.1%.

Rasterization is about 1 ms per field (roughly 20%): bypassing `raster_draw`
raised the 9,000-field rate from about 5.5 to 4.5 ms/field. The raster fast paths
are therefore a smaller lever than the CPU. DMA direct RAM copies are neutral
to slightly positive within run variance; they remove per-word bus dispatch but
the game's frame is not DMA-bound. The GTE intrinsic replacements are below the
profile's separate visibility.

Bit-exact checks: the textured-polygon GPU manifest passes 19/19, and a
RenderTexturePolygon15BPP field dump has byte-identical `.tags` and `.vram`
files before and after the raster changes.

The ALU benchmark (`psx_bench --path all --cycles 20000000`) moved from 135M to
176.5M cycles/s through the JIT path with the block-boundary bookkeeping
prototype, before block chaining.

## Goals / Non-Goals

Goals:

- Keep the existing architectural contract: every accelerated path must produce
  the same registers, pc state, cycles, and device effects as the reference
  path. Performance work may not change what the guest observes.
- Make the hot block loop cheaper per instruction and per block, and make the
  scheduler stop less often without losing device time.
- Make the reference game workload reproducible and comparable from the CLI.

Non-goals:

- Cycle-accurate CPU, bus, GPU, or SPU timing.
- New dependencies, general-purpose allocation, exceptions, RTTI, and heap
  use in the core.
- Game-specific boot or rendering shims. The benchmark may script input only
  through the pad protocol.
- Replacing the block interpreter or the precise single-step path.

## Decisions

### JIT bookkeeping moves to block boundaries

The generated code no longer writes `current_pc`, `exception_taken`,
`delay_next`, `pc`, or `next_pc` for every op. It writes the fetch cost, and the
block end restores the architectural state once, exactly as the interpreter
would after the last op:

- `current_pc` = address of the last executed op.
- No control transfer: `pc` = `block.pc + 4 * count`, `next_pc` = `pc + 4`.
- Control transfer with an inlined delay slot: `pc = next_pc`, `next_pc =
  pc + 4`, where the branch op already installed the target or fall-through.
- Control transfer whose delay slot ran as a helper: the helper already folded
  `next_pc`, so the block end leaves it alone.
- `delay_next` is cleared unless the last op is itself a control op.

Helper ops still expect the interpreter contract: before a helper at index `i`,
the block restores `next_pc = block.pc + 4 * (i + 1)` unless the previous op
was a branch, whose target must remain for the delay slot. Every op that can
fault sets `current_pc` on its cold path before calling the C helper.

A store that sets `Bus::immediate` exits through a per-op stop block. That block
emits the pc state for the instruction that ran: `pc = op_pc + 4` for a normal
op, or the branch target fold for a delay-slot op. Fault exits keep the
exception state produced by `take_exception`.

Alternatives rejected:

- Keeping the per-op stores and only batching the fetch-cost add. This leaves
  six stores per instruction and does not address the dominant cost.
- Shadowing `pc`/`next_pc` in host registers. It saves stores but adds a
  flush/restore contract around every helper call and complicates the stop
  paths more than the block-end restore.

### Compiled blocks chain through a shared root frame

Each compiled block gets two entry points:

- The normal entry used by `cpu_run_until` and the differential tests. It
  performs the existing push/pop frame, stores the root start cycle, and sets
  `rbx`, `rbp`, `r12`, `r13`, `r15`.
- A chain entry used only from generated code. It sets `r14` to its own
  `CachedBlock`, preserves the root frame's start-cycle slot, and jumps to the
  body. It does not push/pop registers or allocate a frame.

`CachedBlock` gains a `jit_chain_entry` pointer, written by the backend at
compile time. `jit_compile` still returns the normal entry so callers and tests
are unchanged.

At a normal block end, after the deadline and pending-interrupt checks, the
generated code resolves the successor inline:

1. Hash `cpu.pc` into `CodeCache.blocks`.
2. Compare the block's `pc`, `jit_chain_entry != null`, `generation` with the
   bus code generation, `map_generation` with the bus mapping, and the
   `paranoid` flag.
3. On success, restore the root registers and jump to the chain entry.
4. On failure, call `cpu_jit_chain` as today, then restore and jump to the
   chain entry it returns.

`cpu_run_until` keeps entering the normal entry. The cold resolver returns the
chain entry for generated callers. Observation PCs, non-RAM successors,
uncompiled blocks, mapping changes, guest flushes, and pending interrupts all
fail the inline checks and return to the runner.

The pending-interrupt test stays before chaining, so a device interrupt raised
between two blocks is still taken before the successor executes. The inline
lookup verifies the same mapping and generation fields `code_cache_lookup`
checks, so a stale block cannot be entered. `paranoid` disables the inline
lookup.

Alternatives rejected:

- Patching each block's exit to a fixed successor address. It avoids the hash
  lookup but needs back-patching from both directions, breaks on every
  generation flush, and complicates the watch list. The inline lookup is
  smaller and stays correct under the existing invalidation contract.
- Keeping one entry and pushing/popping on every chained block. It works, but
  the frame is a large fraction of a short block's cost.

### Slow-device batch grows to 256 cycles

`MACHINE_DEVICE_BATCH_CYCLES` becomes 256, the finest value that cuts the
scheduler stop count by 8 without changing any device total. It is still one
eighth of an SPU sample (768 cycles) and about one twenty-fifth of NTSC scanline
time (2152.5 cycles). GPU scanline, SPU sample, DMA completion, and run-budget
deadlines continue to bound the CPU run independently, so a 256-cycle batch
only changes timer/SIO/CD-ROM servicing granularity.

Alternatives rejected:

- 768 cycles: it coincides with one SPU sample but desynchronizes from the GPU
  line and DMA cursors in practice, and prototype runs were not faster than
  256.
- 2048 cycles or "service at GPU lines only": timer interrupt latency would
  exceed a scanline and a polling loop that reads a timer could see up to
  121 us of staleness. This is too visible for a high-level emulator that still
  promises device totals.
- Lazy timer reads with a computed current value: more accurate and a good
  future change, but it changes the timer module's contract and is not needed
  to remove the scheduler overhead.

### DMA copies main-RAM spans in bulk

Each channel keeps its current ordering and fault rules. A transfer takes the
bulk path only when the current source and destination are both main RAM,
word-aligned, and no device side effect is involved:

- GPU upload lists: read linked-list headers from RAM directly; GPU register
  words still pass through `gpu_write` because command decoding is the device
  effect.
- GPU-to-RAM and CD-ROM/SPU/MDEC-to-RAM: read the device word (or buffer) and
  write RAM through a direct word store.
- OTC: fill the chain backwards through a direct span write.
- SPU and MDEC device ports still call their handlers for every word; only the
  RAM side changes.
- Any mirror, device destination, unaligned word, or fault falls back to the
  existing per-word `bus_*` path.

The bulk paths use `mem_copy`/`mem_move` and the existing arena-backed RAM. A
RAM word is at `ram + (physical & (BUS_RAM_SIZE - 1))` behind the current
mirror check, so the existing address validation still runs.

### Rasterizer specializes the common span

Spans are the rasterizer's unit of work. The common cases get dedicated loops:

- Solid, no dither, no semi, no mask: write the same 15-bit word for the whole
  run, and skip the tag store when no tag buffer is active.
- Untextured with dither or semi: keep the existing arithmetic but select the
  loop once per span rather than branching per pixel.
- Textured: hoist the texture-window mask/offset, page base, depth, and CLUT
  base outside the pixel loop; the per-pixel work keeps the exact wrapping and
  mask rules. Bilinear and mask combinations stay on the existing path.
- Rectangle rows use the same span loops, so a rectangle fill does not pay
  triangle edge tests.

Every pixel value and tag must match the existing rasterizer; the golden-image
GPU suite and the pixel-tag dumps are the acceptance test.

### SPU voice loop removes idle work

The mixer already skips voices whose envelope is off. The change adds:

- Skip envelope and sweep ticking when the voice is not playing or its phase
  cannot change.
- Hoist the main-volume enable/mute test out of the per-sample voice loop in
  the common enabled case.
- Keep one 64-bit mix accumulator and clamp once at the output, as today.
- Avoid the per-voice `voice_tick` function boundary by keeping the common
  playing path in the sample loop.

The sample count, noise LFSR cadence, envelope steps, and Gaussian table stay
bit-identical. The SPU golden-audio suites are the acceptance test.

### Benchmark surface

`psx_bench` gains a `game` path that mirrors the frontend's machine setup:

- `--bios`, `--cd`, `--rom`, `--frames`, `--press button@field,...`,
  `--report N`, `--shot PATH`.
- The run loop calls `machine_run(..., stop_on_frame=true)`, acknowledges
  observation PCs, applies the scripted pad through `MachineConfig::pad_input`,
  and counts presented fields.
- Reporting is per bucket and for the whole run: ms/field, fields/s, cycles/s.
- Snapshots are written as binary PPM through `gpu_display_row`, avoiding a
  new image dependency in `psx_bench`.

The benchmark is a tool, not a test harness. It must not change guest memory or
device state outside the pad protocol.

### GTE and remaining memory costs are measured before changing

`count_leading_zeroes_32` and `normalization_shift_16` are candidate intrinsic
replacements, but the GTE is not yet shown to be a frame hotspot. The design
keeps the GTE out of the first implementation batch and adds it only if the
game benchmark's per-bucket profile shows it after the JIT and raster work.

## Risks / Trade-offs

- [JIT block-end state diverges from the interpreter] → The differential tests
  compare registers, COP0, HI/LO, pending loads, pc/next_pc/current_pc,
  delay-slot flags, exceptions, and cycles for straight-line, branch, load,
  fastmem, and memory blocks. The game benchmark snapshot and the CPU suites are
  the broader net.
- [A device store stops the block with a stale pc] → Every checked store gets a
  per-op stop block; the fast path jumps around it. New scenarios cover normal
  and delay-slot stores.
- [Inline chaining enters a stale or observation block] → The inline lookup
  verifies pc, compiled entry, code generation, and mapping generation, and is
  disabled by `paranoid`. The cold resolver still checks the watch list.
- [Chained blocks skip the per-block interrupt check] → The pending-interrupt
  test stays in the block end before chaining; a pending line returns to the
  runner. This is the same place the current generated code checks it.
- [256-cycle device batching changes timer-visible timing] → Timer totals are
  exact; only interrupt latency and read staleness grow to at most 256 cycles
  (7.6 us). `ps1_docs/system/timers.md` and `memory-transfer` timing assertions
  are the canaries. The constant stays named and tunable.
- [DMA bulk copy changes fault or mirror behavior] → Bulk paths are gated on
  both endpoints being main-RAM words behind the existing mirror check; every
  other case keeps the per-word path. The DMA suite and the game boot cover the
  CD and GPU lists.
- [Raster fast paths change a pixel] → The golden-image GPU suite and the
  field pixel-tag dump must be byte-identical for the reference workloads.
- [Benchmark thresholds are machine-dependent] → The floors are documented
  against the reference machine and every run reports the raw numbers, not just
  pass/fail.

## Migration Plan

1. Land the benchmark path first so every later change is measured on the same
   workload.
2. Land JIT bookkeeping and chaining as separate commits, each with the
   differential tests and the CPU suites.
3. Land the scheduler batch, then DMA, raster, and SPU as independent commits,
   with the game benchmark before and after each.
4. Keep the precise path and the block interpreter untouched as the correctness
   reference. If a change cannot pass the differential or golden suites, it is
   reverted without touching the rest.

## Open Questions

- Whether the GTE division/normalization loops need intrinsic replacements
  after the JIT and raster work.
- Whether the SPU can batch inactive voices more aggressively once the sample
  loop is measured separately.
