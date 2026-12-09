# Proposal

## Why

A whole-codebase audit found a bucket of small, proven defects that are cheap
to fix individually but decay silently if left: warnings are not errors,
the generated debug schema can go stale unnoticed, dead/write-only state
accumulates in device structs, startup zeroing work is duplicated, and the
debug trace callback is installed unconditionally (string-matching region
names on every I/O access) even though the `platform/debug-server` spec
already requires an idle listener not to slow emulation. These are
independent, low-risk cleanups best landed as small single-purpose commits
before the larger performance and structural changes that follow.

## What Changes

- **CI/build gates**: add a `PSX_WERROR` option (on in CI) so compiler
  warnings fail the build, and register the debug-state schema freshness
  check (`psx_debug_state_check`) as a `ctest` test so a stale
  `debug_state_schema.inc` fails the suite instead of passing silently.
- **Dead state removal**: delete write-only/duplicate fields
  (`SpuVoice::vol_left_reg`/`vol_right_reg`, `Cdrom::hchpctl`,
  `Gpu::vram_upper_enable`, `Gpu::copy_pixels`/`read_count` duplicating
  `*_remaining`, dead `JitCallsite` fields, unreachable
  `CARD_PHASE_READ_END`/`CARD_PHASE_WRITE_END`), then regenerate the debug
  schema. **BREAKING** (debug interface only): the removed duplicate fields
  no longer appear as debug-state paths (e.g. `spu.voice[3].vol_left_reg`);
  canonical values remain reachable via the register-file fields.
- **Named constants**: name the duplicated hardware costs and masks
  (`BUS_RAM_DATA_CYCLES`, BIOS fast/slow cycles, divide latency,
  `DMA_ADDRESS_MASK`, `DMA_BLOCK_WORDS_WRAP`) and derive JIT immediates
  (cost−1) from them; unify DMA BCR word-count decoding on the existing
  `dma_block_words()` helper (currently only MDEC uses it).
- **Startup waste**: make page-table rebuilds happen once after region
  registration instead of once per `bus_register` (~10 rebuilds per
  `machine_create`), and allocate the `JitContext` registry arrays with
  `push_array_no_zero` (counts already govern validity) instead of zeroing
  ~3.3 MiB at creation.
- **Ownership**: store `Disc const*` in `Cdrom` instead of copying the whole
  disc table by value, eliminating the aliasing hazard between the host
  `Launch` copy and the machine copy (and the stack copy in `cdrom_reset`).
- **Trace gating**: install the machine debug-trace callback only when a
  JSON client is attached and a trace is requested, bringing the
  implementation in line with the existing idle-listener speed requirement;
  sample pad input only at SIO0 phase 0 instead of every byte.
- **Hygiene**: fix the stale "256 CPU cycles" comment above
  `MACHINE_DEVICE_BATCH_CYCLES` (768), add the missing
  `static_assert` that `CHANNEL_NAMES` matches `Channel::Count`, check the
  `LogFileSink::truncate()` reopen, and warn on unknown INI keys in
  `settings.cpp` (bad values already warn).

No guest-visible behavior changes: no register semantics, timings, or
command handling change in this change. Out of scope: performance work in
the JIT/raster/DMA hot paths (`hot-path-performance`) and structural splits
(`structural-refactors`); no formatter is configured in this project
(AGENTS.md), so no formatting enforcement is added.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `platform/build-config`: release builds in CI treat warnings as errors,
  and the debug-state schema freshness check runs as part of `ctest`.
- `platform/ci-release`: the release pipeline fails on a warning-as-error
  build failure or a stale generated debug schema before publishing.

## Impact

- Affected code: `src/core/log.cpp`, `src/emulator/{bus,cpu,cdrom,dma,gpu,jit_x64,machine,memory_card,sio0,spu}.cpp` and headers, `src/platform/{settings,debug_server}.cpp`, `src/CMakeLists.txt`, `cmake/CompilerWarnings.cmake`, `.github/workflows/release.yml`, generated `src/platform/debug_state_schema.inc`.
- Debug-interface breakage (internal only): removed duplicate debug-state paths listed above; clients must use the canonical register-file fields.
- No new dependencies; no public CLI changes. `psx_test`, PeterLemon CPU, and (where registered) GPU ROM suites must stay green per commit.
