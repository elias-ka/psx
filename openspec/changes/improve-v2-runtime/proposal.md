# Proposal

## Why

The timer step is still a first-order host cost. A profile of the existing
benchmark binary reports timers at 21.8% of the precise path, and batching the
device fan-out every 32 cycles did not reduce the per-cycle timer work: the
inner loop still ticks each channel one cycle at a time. At the same time, the
developer loop lacks machine-level regression checks (TTY text is the only
signal), test selection is manual, and the parsers carry duplicate endian
helpers. This change spends the next round on measured runtime cost and
observability, without changing emulated behavior.

## What Changes

- Replace the per-tick timer loop with a next-event advance that jumps to the
  next compare or overflow. Keep the old loop as a reference and add a
  randomized differential test over counter, target, mode and cycle counts.
  Behavior is unchanged; `ps1_docs/system/timers.md` remains the source of
  truth. Follow-up, only if the first step measures well: a timer deadline in
  the scheduler with a lazy sync before register reads.
- Add a stable machine digest and per-tile framebuffer hashes with
  `--digest`, `--record-digest` and `--expect-digest`. A digest line records
  RAM, VRAM, SPU and CPU state; a tile grid localizes GPU mismatches without
  reference PNGs.
- Replace the manual `test_base` call list with a `TestCase` registry that
  supports `--list`, `--filter` and per-test timing, and split the file by
  domain so the test build parallelizes.
- Add log categories (`--log cd,dma,gpu,spu`) with a thread-safe sink for the
  worker and main threads, and a small block/PC ring buffer dumped on a test
  timeout or check failure. Replace the ad-hoc `trace_cd`/`trace_gpu` prints.
- Add a bounds-checked `ByteReader` and use it for the PS-EXE header and ISO
  directory records; remove the duplicate little-endian helpers.
- Run a benchmark-gated hot-layout experiment: `alignas(64)` on the hot
  structs, `CachedBlock::words` moved to a paranoid-only side array, and
  per-block hit counters behind `--profile-blocks`. Keep only what the
  benchmark shows.
- Small standard-library wins: `std::countl_zero` for the GTE leading-zero
  loops, `std::clamp` where types already match, `std::source_location` in
  `check_fail`, a 64-bit `file_read` size, a `StrBuilder` for host path joins,
  and `std::span`/`std::array` at the host boundaries.
- Add `clang-tidy` and `clang-format` check targets. Both tools are already
  installed; the repo has `.clang-format` but no check.
- **Out of scope**: fuzzing, a CI matrix, `PSX2_WERROR`, save states, a GDB
  stub, a replay format, GPU/SPU algorithm changes before the profiler points
  at them, and any emulated-behavior change. The timer and layout work is
  behavior-preserving and must prove it with the differential test and the
  benchmark.

## Capabilities

### New Capabilities

- None. This change is performance, diagnostics and developer tooling; it does
  not change externally observable emulator behavior, so `.openspec.yaml` sets
  `skip_specs: true`. The timer advance must match the reference loop, and the
  digest modes are additive developer flags.

### Modified Capabilities

- None. `emulator/timers` keeps its current requirements; this is an
  implementation optimization with a differential test, not a behavior change.

## Impact

- `src/v2/timers.cpp`, `timers.h`, `machine.cpp`, `benchmark.cpp`: timer
  advance, profile split, digest hooks.
- `src/v2/test_base.cpp`, new test TUs/header, `CMakeLists.txt`: registry,
  filter, split, differential test.
- `src/v2/main.cpp`, `frontend_sdl.cpp`, the runners: `--log`, ring buffer,
  digest options, `StrBuilder`.
- `src/v2/disc_iso.cpp`, `test_harness.cpp`, new `bytes.h`: `ByteReader`.
- `src/v2/gte.cpp`, `spu.cpp`, `raster.cpp`, `base.h`, `base.cpp`: small
  standard-library wins.
- `src/v2/block_cache.h`, `block_cache.cpp`, `machine.h`: layout experiment.
- `.clang-tidy`, `cmake/`: check targets.
- `BENCHMARK.md`: record the new timer and layout measurements.
