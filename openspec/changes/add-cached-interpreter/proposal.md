# Proposal

## Why

The v2 interpreter is near real time on today's test workloads but has little
headroom. Every guest instruction pays for field decode, PC and delay-slot
bookkeeping, pending-load shuffling, an interrupt check, and the per-instruction
device fan-out in `machine_step`. The earlier `fast-core` work showed that the
fixed per-step fan-out, not opcode dispatch, dominated the remaining cost, and a
per-instruction decode memo would remove only the cheapest part of it. Headroom
for heavier software and slower hosts needs block-level execution and a machine
loop that runs until a device event instead of stopping at every instruction.

The goal is general throughput headroom, not repairing one game's frame pacing.
`openspec/changes/archive/2026-11-19-fast-core/design.md` is the measured
baseline for this reasoning.

## What Changes

- Add a RAM-only cached block interpreter. Straight-line instruction blocks are
  decoded once into precomputed operands, branch targets, link values, fetch
  costs, and handler ids, then executed with the existing architectural
  semantics. `cpu_step` remains the exact one-instruction path.
- Add a scheduled machine run loop, `machine_run`, which executes CPU blocks
  until the next device deadline (GPU line, SPU sample, DMA, slow-device tick)
  or an external stop (frame boundary, observation PC, cycle budget). Devices
  are advanced by the exact elapsed cycles, with block-granular observation.
  `machine_step` remains the precise one-instruction reference path.
- Keep the existing `PendingLoad`/`written_mask` behavior exactly in the first
  block runner. Add static load-delay specialization (commit immediately when
  the delay slot does not read the destination) as a separate, verified step.
- Invalidate cached blocks on the guest's cache-flush contract: a write to the
  cache-control register at `FFFE0130h`, a bus mapping change, a machine reset,
  or a host-side PS-EXE load. Blocks are validated lazily by a generation
  counter; there is no per-store version bump.
  `ps1_docs/kernelbios/file-execute-and-flush-cache.md`,
  `ps1_docs/cpu/cpuspecifications.md`.
- Stop the scheduled run at observation PCs so the sideload hook and the BIOS
  TTY call sites remain visible to the existing pollers.
- Convert test and harness instruction budgets to emulated-cycle budgets and
  route the ROM runners through the scheduled path.
- Add a reproducible throughput benchmark and a ratio acceptance criterion.
- **BREAKING** (test contract): the machine's field-boundary and interrupt
  observation becomes block-granular on the scheduled path. The perceptual
  behavior is unchanged; timing assertions in `psx2_test` that assume one
  instruction per machine step keep using the precise `machine_step` path.

Out of scope: a JIT or recompiler, host code generation, caching BIOS or I/O
fetches, event-driven timers, dirty-page invalidation, GPU/rasterizer work,
cycle-accurate timing, and any change to the frozen v1 emulator.

## Capabilities

### New Capabilities

- `emulator/block-execution`: cached straight-line block execution with the
  same architectural effects as repeated single steps, RAM-only caching,
  generation-based flush invalidation, and fallback for uncacheable fetches and
  observation PCs.

### Modified Capabilities

- `emulator/machine`: adds the scheduled run loop, per-device event deadlines,
  immediate I/O events, and block-granular observation while preserving the
  precise `machine_step` path.
- `emulator/sideload`: the scheduled run loop stops before the sideload hook so
  the BIOS-to-PS-EXE handoff remains observable.
- `testing/cpu-harness`: instruction budgets become emulated-cycle budgets and
  the harness observes the scheduled path through watch PCs.
- `platform/build-config`: adds the throughput benchmark and its ratio floor.

## Impact

Affected code:

- `src/v2/block_cache.{h,cpp}` (new): block directory, builder, runner,
  generation, and watch-PC exclusion.
- `src/v2/cpu.{h,cpp}`: block-aware execution and the static load-delay
  specialization. Load-delay and exception ordering are unchanged in the first
  block runner. `ps1_docs/cpu/cpuspecifications.md`.
- `src/v2/machine.{h,cpp}`: `machine_run`, event deadlines, device service
  ordering, immediate events, watch PCs, and cycle budgets. `machine_step`
  remains.
- `src/v2/bus.{h,cpp}`: code generation counter, immediate-event flag, and the
  cache-control write hook.
- `src/v2/main.cpp`: the frontend runs the scheduled path and keeps TTY polling.
- `src/v2/test_harness.{h,cpp}` and the CPU/PeterLemon/SPU/GPU runners: cycle
  budgets, watch PCs, and scheduled-path execution.
- `src/v2/test_base.cpp`: precise machine tests stay; add scheduled-path and
  differential coverage.
- `src/v2/CMakeLists.txt`: new sources and a benchmark target or mode.

Hardware references: `ps1_docs/system/memorymap.md` (RAM and BIOS ranges),
`ps1_docs/cpu/cpuspecifications.md` (load delay, fetch costs, cache control),
`ps1_docs/kernelbios/file-execute-and-flush-cache.md` (FlushCache contract),
`ps1_docs/gpu/timings.md` (scanline and field timing),
`ps1_docs/system/interrupts.md` (IRQ lines),
`ps1_docs/system/dmachannels.md` (DMA start and completion).

Validation: PeterLemon CPU suite, amidog, JaCzekanski CPU tests, SPU and GPU
suites, BIOS boot to the sideload hook, a self-modifying-code test, and a
differential comparison of the block path against `cpu_step`.

No new dependencies. All cache and scheduler storage comes from the machine's
persistent arena; no exceptions or RTTI.
