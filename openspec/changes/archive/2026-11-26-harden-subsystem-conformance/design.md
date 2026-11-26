# Design

## Context

See `proposal.md` for the audit findings and motivation. The relevant current
state:

- `Bus` serves RAM/BIOS/scratchpad through a 64 KiB page table and routes
  everything else through `Region` handlers tagged `OnDie`, `Sbus8`, or
  `Sbus16` (`src/v2/bus.cpp`). `bus_write8/16` truncate the value before
  `dispatch_write` shifts it for `OnDie`.
- `cpu_step` calls `check_interrupt` before fetching the instruction, and
  `take_exception` records `EPC = current_pc` (`src/v2/cpu.cpp`).
- The SPU accumulates 24 voices in `s32` and multiplies by main volume in
  `s32` (`src/v2/spu.cpp`).
- GPU GP0 commands execute synchronously on the last parameter word; an `0xA0`
  upload is a small state machine driven by `copy_active`
  (`src/v2/gpu.cpp`).
- CD-ROM commands, sectors, and CD-DA frames are modelled on the host side;
  the SPU pulls one frame per output frame through `cd_source.frame`
  (`src/v2/cdrom.cpp`, `src/v2/spu.cpp`).
- `Machine` owns the arena, VRAM, SPU RAM, and one 128 KiB card buffer
  (`src/v2/machine.cpp`).

The affected specs are in `specs/`. Requirements already covered by
`emulator/bus`, `emulator/dma`, `emulator/disc`, `emulator/timers`,
`emulator/interrupts`, `emulator/gte`, and `emulator/mdec` are implementation
tasks only and are not restated here.

## Goals / Non-Goals

**Goals**

- Fix the six confirmed high-severity defects without changing the public
  machine/frontend interfaces.
- Make each fix independently revertible.
- Keep the core allocation-free: no new heap use, all new state arena-owned or
  inline in existing structs.

**Non-Goals**

- Cycle-accurate MMIO timing, FIFO depth, or GTE landing delays.
- SPU reverb, capture buffers, analog pads, multitap, cheat devices, and
  subchannel/LibCrypt beyond `GetQ`.
- Relocating expansion windows or executing expansion code.
- Reworking the CD-ROM command scheduler beyond the requirements in
  `specs/emulator/cdrom/spec.md`.

## Decisions

### 1. Partial-word MMIO passes the full source word

`bus_write8/16/32` SHALL pass the untruncated GPR value and the access width to
`dispatch_write`. For `RegionKind::OnDie`, the handler receives
`value << ((paddr & 3) * 8)` and width 4, matching the documented on-die latch;
RAM, BIOS, scratchpad, and `Sbus*` keep width masking and decomposition.
`cpu.cpp` store paths must stop pre-masking; `dma.cpp` and `machine.cpp` need no
change because they already treat on-die writes as full words.

*Alternatives:* per-device byte-lane merging (rejected: hardware latches the
shifted word, and byte enables are ignored per
`ps1_docs/system/partialwordwrites.md`); read-modify-write in `Bus` (rejected:
it would preserve bits the hardware clears and needs a device read).

*Risk:* existing device tests that write with `sb`/`sh` and expect masked
behavior will change. Audit those cases first; they are the ones the doc calls
out as wrong.

### 2. GTE interrupt executes the command before vectoring

When `check_interrupt` would take an interrupt and `delay_next` is false, the
CPU peeks the word at `EPC`. If it is a COP2 command
(`opcode == 0x12`, `rs >= 0x10`) it runs the existing COP2 handler and charges
its documented cycles before `take_exception`, leaving `EPC` unchanged. If the
instruction is in a branch delay slot, the special case is skipped, matching
the doc's warning that the BIOS workaround does not cover delay slots.

*Alternatives:* checking interrupts after every COP2 command (rejected: it
changes `EPC` for the common case and does not reproduce the double-execution
hazard); special-casing only `RTPS` (rejected: any COP2 command can be the
instruction at `EPC`).

*Risk:* double-charging cycles or re-entering exception logic. Implement the
peek as a decode-only path that cannot take exceptions, and keep the normal
fetch/execute path untouched.

### 3. SPU mixes in 64 bits, saturates once

Keep the per-voice accumulation in `s32` (bounded by 24 x 32767) and widen only
the main-volume product: `(s64)mix * main >> 15`, then clamp to `s16`. Add the
CD contribution in the same `s64` accumulator and clamp once at the output.
This matches the doc's saturating mixer and preserves the current level
response; clamping the voice sum before multiplication would change quiet
passages.

*Alternatives:* clamp the voice sum to `±0x7FFF` first (rejected: audible
compression at moderate levels); float mixing (rejected: slower and not
bit-reproducible).

### 4. GPU: explicit upload state and full-width GP1 decode

Add `copy_active = false` and `copy_index = 0` to GP1(01). Split "packet
pending" into "parameter FIFO busy" and "upload waiting": `gpu_update_ready`
reports IDLE 0, WFEP 1, and DREQ according to `dma_direction` during an upload.
Decode GP1 from the full byte: accept `00h-08h`, `10h-1Fh`, `50h/90h/D0h` as the
info alias, and ignore the rest. Mask handling moves into a small
`vram_write_pixel` helper used by the rasterizer, `0xA0`, and `0x80`; `0x02`
keeps a raw writer.

*Alternatives:* queue GP0 words during a readback (rejected for this change:
larger scheduler change, not required for the audited defects); blocking the
GPU instead of clearing `copy_active` (rejected: hangs software).

### 5. CD XA decodes in the CD-ROM device and feeds the existing CD source

The drive decodes 18h/19h real-time blocks into a sector-local stereo frame
buffer (2016 frames at 37.8 kHz for 18h mode, 4032 at 18.9 kHz for 19h). The
existing `cd_source.frame` callback resamples that buffer to one 44.1 kHz frame
per SPU output frame and applies the ATV matrix and mute. Data sectors keep
using the current data-port path. `HSTS` bit 2 is set while the buffer is
active.

*Alternatives:* decode in the SPU (rejected: the SPU has no sector or filter
state, and XA timing belongs to the drive); deliver XA as data and let software
decode (rejected: the hardware path is what games rely on).

*Risk:* linear resampling is an approximation. Record it in the spec delta's
implementation notes and in the task, and gate it behind the existing
`--trace-cd` output for diagnosis.

### 6. Memory-card images are host files loaded into the arena

`MachineConfig` gains `card_path[2]` and `pad_present[2]`. At creation each
configured image is read into the existing 128 KiB arena buffer (or the buffer
is formatted when no path is given). Writes mutate the buffer immediately; the
frontend writes the buffer back on clean shutdown and on `machine_destroy`.
The core never opens files itself outside the existing platform file helpers.
No per-access allocation and no new persistent state.

*Alternatives:* `mmap` the image (rejected: platform-specific and complicates
the posix/win32 split); stream each sector to disk (rejected: syscall per write,
and the card buffer must be readable by the debug interface).

*Risk:* an abnormal exit loses the last writes. Mitigation: write back on every
`machine_destroy` and expose an explicit flush in the frontend shutdown path;
document that a hard kill can lose recent saves.

## Risks / Trade-offs

- Partial-word change touches every on-die store → mitigate with a targeted
  audit of `sb`/`sh` call sites and the soundscope/DMA trace before enabling.
- GTE pre-execution can interact with the block runner's precomputed COP2
  cycles → keep the special case in the single-step path used at exception
  boundaries and add a PeterLemon/GTE manifest case.
- XA resampling and sector-local buffering may not match hardware exactly →
  accept at the current emulation level, record the deviation, and keep the
  data path for non-audio sectors unchanged.
- Card write-back requires frontend changes → land it behind `MachineConfig`
  with a null default so existing tests are unaffected.
- Overlap with `complete-sio0-pad-card` → the SIO deltas add requirements only;
  that change must archive first, and the card/pad protocol requirements it
  replaces are not duplicated here.
- `ps1_docs` says `lwc0`/`swc0` always raise Coprocessor Unusable, but
  `testSwc0Enabled` in the JaCzekanski conformance ROM observes no exception
  with COP0 enabled → the implementation and the CPU delta follow the ROM;
  record a hardware capture if one ever contradicts it.

## Migration Plan

No on-disk format or API break. Behavior changes are confined to the emulated
devices; a rollback is per-commit because each subsystem fix is isolated. The
new `.mcd` path is opt-in.

## Open Questions

- Whether GP1(05) accepts an odd display start on retail hardware (currently
  masked to even); deferrable, no requirement depends on it.
- Whether the `GATM` 0/2 timer modes are worth modelling without sub-scanline
  timing; recorded as a non-goal until a title needs them.
- Exact XA resampling ratio for 18.9 kHz material; the linear approximation is
  adequate until an audio capture comparison exists.

## Deliberate non-goals

These are the audit's remaining "missing" items, recorded as accepted
limitations rather than hidden gaps:

- Timer `GATM` modes 0 and 2 (pause during hblank / reset-and-pause) need
  sub-scanline time the batched device clock does not carry; the modes are not
  modelled.
- Expansion-port relocation, Delay/Size windows, instruction fetch, DMA channel
  5, and cheat devices stay out of scope; the regions remain inert open bus.
- SPU reverb and the four capture buffers stay unimplemented; IRQ9, mixing, and
  envelopes are covered.
- XA-ADPCM is 4-bit only and ignores emphasis; 8-bit XA stays silent.
- GPUSTAT bit 13 changes at the field boundary in 480i; the documented
  intra-field transition relative to `Y2` is not modelled. An out-of-range `Y2`
  still produces one field-boundary IRQ0, where the documentation reports none;
  keeping the request avoids hanging software that waits on VBlank.
- The SPU enable and mute bits gate voices only. The CD input path follows the
  I2SA enable bit, as the documentation describes.
- The expansion windows are modelled as all-ones open bus. The documentation's
  memory-map rows describe the windows but not the undriven value, so the delta
  spec records all-ones as the chosen observable behavior.
- The low-severity GPU, CD, CPU/GTE, and MDEC items in tasks 7.1-7.3 are fixed
  where the conformance ROMs and existing tests cover them; the remaining
  hardware details noted in `verification.md` are accepted polish.

