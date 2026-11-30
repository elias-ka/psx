# Proposal

## Why

Frame time is now the limiting factor for the emulator. On the reference
machine, Crash Bandicoot (USA) averages about 6.1 ms per NTSC field over 9,000
fields (roughly 163 fields/s), but heavier gameplay buckets reach 7.7 ms and
the remaining headroom comes from per-instruction and per-block overhead rather
than from emulated work. The JIT still performs six bookkeeping stores per
instruction, returns to C at every block boundary, and re-enters a full register
save/restore frame for every chained block. The scheduler also stops the CPU
every 768 cycles, and the DMA, rasterizer, and SPU inner loops still pay
per-element checked-bus and per-pixel branching costs.

A 60 Hz field has 16.67 ms. Raising the average to at least 180 fields/s
(5.6 ms/field) gives the PAL 50 Hz case and slow host machines usable headroom,
and it makes the emulator meaningfully faster than the existing 1.2x-2.5x
real-time range on the reference workload.

## What Changes

- **JIT hot path slimmed.** Per-instruction pc, delay-slot, and exception
  bookkeeping collapses to one fetch-cost add and one block-boundary restore.
  A store that ends the block still reports the exact architectural pc.
- **JIT block chaining without a host call.** The generated block end resolves
  the next compiled block inline from the code cache and tail-jumps to a chain
  entry that skips the register save/restore frame of the root call. The C
  resolver remains the cold path for uncompiled, observation-PC, and non-RAM
  successors.
- **Scheduler stop interval widened.** The slow-device batch moves from 32 to
  a conservative 256 cycles, with the GPU scanline, SPU sample, DMA, and run
  deadlines still bounding the run. Timer lateness stays well below one
  scanline and no device time is dropped.
- **DMA moves RAM in bulk.** GPU list uploads, OTC chains, SPU transfers,
  CD-ROM sectors, and MDEC blocks copy through the RAM backing directly when
  both endpoints are RAM, falling back to `bus_*` for every device, mirror, or
  fault case.
- **Rasterizer fast paths.** Solid and untextured spans get a straight fill
  path, textured spans hoist the constant texture-window and mask work, and
  per-pixel tag-store and dither branches are split out of the common loop.
- **SPU voice loop trimmed.** Silent voices leave the mixer early, envelope and
  sweep state is skipped when a phase cannot change, and the Gaussian mix keeps
  one accumulator without redundant clamping.
- **Full-machine benchmark.** `psx_bench` gains a reproducible game path with a
  field budget, scripted controller input, periodic speed buckets, and an
  optional PPM frame dump, so frame-time claims are reproducible from the CLI.

Out of scope: cycle accuracy beyond the documented high-level model, new
dependencies, BIOS/kernel reverse engineering, game-specific boot shims, and
any change to emulated hardware behavior.

## Capabilities

### New Capabilities

- `testing/game-benchmark`: a reproducible full-machine field benchmark with
  scripted input, field-rate reporting, and frame snapshots.

### Modified Capabilities

- `emulator/jit-execution`: JIT block-boundary state restoration and inline
  block chaining requirements, plus a measurable JIT throughput floor.
- `emulator/machine`: the slow-device batch interval and its accuracy bound.
- `platform/build-config`: the documented throughput workload, the game field
  benchmark, and new throughput floors.

## Impact

- `src/emulator/jit_x64.cpp`, `block_cache.{h,cpp}`, `cpu.cpp`: JIT bookkeeping,
  chain entries, and direct successor resolution.
- `src/emulator/machine.h`, `machine.cpp`: device batch constant and scheduled
  run.
- `src/emulator/dma.cpp`: bulk RAM transfer paths.
- `src/emulator/raster.cpp`, `gpu.cpp`: span and texture fast paths.
- `src/emulator/spu.cpp`: voice mixing loop.
- `src/tools/benchmark.cpp`: game benchmark, scripted input, snapshots.
- `ps1_docs/cpu/cpuspecifications.md`, `ps1_docs/system/timers.md`,
  `ps1_docs/system/dmachannels.md`, `ps1_docs/gpu/render-polygon-commands.md`,
  and `ps1_docs/spu/soundprocessingunitspu.md` define the behavior that must
  remain equivalent.
- No public API change. Emulated behavior is unchanged outside documented
  batch granularity; the frame-time floors are the only observable difference.
