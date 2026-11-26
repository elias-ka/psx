# Proposal

## Why

A read-only conformance audit of the six v2 device subsystems against
`ps1_docs/` found six confirmed high-severity defects and several
specification gaps:

- the CPU can vector an interrupt before a COP2 command executes, and the BIOS
  handler then skips that command (`cpuspecifications.md`, "Interrupts vs GTE
  Commands");
- on-die `sb`/`sh` stores are masked to their operand width instead of driving
  the full GPR (`partialwordwrites.md`), which the BIOS soundscope depends on;
- the SPU mixer overflows `s32` before main volume, and IRQ9 does not exist;
- GP1(01) cannot end a cut-short CPU-to-VRAM upload, wedging the GPU;
- CD `Play` restarts a track instead of using the pending `Setloc`, and the
  CDDA read gate tests the double-speed bit instead of bit 0;
- real-time XA-ADPCM is never decoded, `GetQ` is missing, and memory cards are
  never loaded from or saved to a host image.

Parts of the intended behavior are already in the main specs and are violated
by the implementation (`emulator/bus` partial writes, `emulator/dma` linked-list
`MADR`, `emulator/memory-card` unsupported-command ACK, `emulator/disc` INDEX 00
pregap). This change captures those as implementation tasks without rewriting
the requirements, and adds spec deltas only where the intended behavior is
missing or wrong.

## What Changes

- **CPU / bus foundations:** execute a GTE command before vectoring an interrupt
  taken on it; keep `mtc0`/`mfc0` garbage registers in bounds and report
  `Cause.CE`; implement `BC0F`/`BC0T` and `lwc0`/`swc0`; drive the full GPR on
  on-die 8/16-bit stores. **Behavioral change:** interrupt delivery on a COP2
  instruction.
- **SPU:** saturate the voice sum in 64 bits before main volume; implement the
  all-ones envelope/sweep rate; add interrupt source 9 and STATX bits 7-10;
  advance the CD input every output frame; fix negative-phase sweep saturation
  and the pitch-modulator idle output.
- **GPU:** clear `copy_active` on GP1(01); apply the mask bit to CPU-to-VRAM and
  VRAM-to-VRAM transfers; report WFEP/DREQ correctly during an upload; decode
  the full 8-bit GP1 command; blend semi-transparent lines.
- **CD-ROM / disc:** make `Play` honour the pending `Setloc`/current position
  with a seek phase; test CDDA with `Setmode` bit 0; continue a read without a
  new `Setloc`; decode real-time XA-ADPCM into the CD audio path; implement
  `GetQ`; accept 2336-byte Mode 2 cue tracks and address INDEX 00 pregaps.
- **SIO / memory card:** require transmitter enable and `/CS` for a transfer;
  load and save a 128 KiB card image; populate both ports independently;
  implement the multitap only far enough to keep empty-slot behaviour correct
  (full multitap and analog pads remain out of scope).
- **PIO / expansion:** specify the existing inert EXP1/EXP2/EXP3 model as the
  intended behavior and record base/size relocation, instruction fetch, DMA5,
  cheat devices, and the DEV0 ROM entrypoints as explicit non-goals.

Explicitly out of scope: SPU reverb and capture buffers, analog/DualShock pads,
rumble, multitap, PocketStation, cheat devices, CD subchannel/LibCrypt beyond
`GetQ`, 2336-byte images beyond cue loading, and cycle-accurate FIFO/timing
behavior. `emulator/bus`, `emulator/dma`, `emulator/timers`,
`emulator/interrupts`, `emulator/gte`, and `emulator/mdec` need no requirement
changes: their defects are implementation gaps against text they already carry,
except the timer `GATM` 0/2 limitation, which this change records as a
documented non-goal rather than implementing sub-scanline gating.

## Capabilities

### New Capabilities

- `emulator/expansion-port`: the inert EXP1/EXP2/EXP3 model, its open-bus read
  behavior, and the guarantee that the boot path never depends on expansion
  hardware.

### Modified Capabilities

- `emulator/cpu`: add the GTE-command interrupt rule and the COP0
  garbage-register/branch/load-store encodings; require `Cause.CE`.
- `emulator/gpu`: add GP1(01) upload abort, full 8-bit GP1 decode, WFEP/DREQ
  during an upload, and semi-transparent lines; the mask requirement already
  covers copy transfers.
- `emulator/spu`: add IRQ9 and STATX DMA-request bits, the all-ones rate, volume
  sweep phase rules, CD-input advance, and the idle pitch modulator.
- `emulator/cdrom`: change `Play`/read/location semantics, add XA-ADPCM decode
  and `GetQ`.
- `emulator/sio0`: add independent per-port population.
- `emulator/memory-card`: add host-image persistence.

## Impact

- Code: `src/v2/{cpu,bus,gpu,spu,cdrom,disc,sio0,memory_card,machine,dma}.cpp`
  and their headers; `machine.h`/`machine.cpp` for card-image configuration.
- Tests: `test_base.cpp`, `spu_test_runner.cpp`, `gpu_test_runner.cpp`, and the
  CD-ROM, SIO0, and CPU test manifests.
- Docs: `ps1_docs/cpu/cpuspecifications.md`, `system/partialwordwrites.md`,
  `gpu/*`, `spu/soundprocessingunitspu.md`, `cdr/cdromdrive.md`,
  `sio/controllersandmemorycards/*`, `pio/expansionportpio.md`.
- Ordering: the SIO deltas assume `complete-sio0-pad-card` lands first; the
  card/pad protocol requirements it replaces must not be duplicated here.
