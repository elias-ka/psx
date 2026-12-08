# Proposal

## Why

The run loops re-test run-invariant policy on hot entries:
`cpu_run_until` checks JIT-enabled/cache/stats conditions several times
per block plus a duplicated cacheability probe, and `machine_service_due`
repeats the profile-pointer test about a dozen times per device batch
(`src/emulator/cpu.cpp`, `src/emulator/machine.cpp`). Each branch is
predictable, so the prize is small, but the tests are pure overhead on
every block entry in every execution mode. Separately, the emulator uses
no `[[likely]]` annotations anywhere, leaving branch layout of the
page-hit, block-local, timer-bulk, and DMA-pending paths to chance.

## What Changes

- Templatize `cpu_run_until`/`machine_run` bodies on
  `Stats × JIT × Profile × SpuClock` policy booleans, dispatched once at
  entry; hoist the duplicated cacheability probe into the dispatch.
- Add `[[likely]]` to the page-hit branch in the bus, the block-local
  flag, the timer bulk path, and the empty-DMA-pending guard as one
  annotation-only commit.

Internal optimization, no guest-visible change; `skip_specs: true`.
Out of scope: precise `machine_step` path (correctness reference),
scheduler policy, JIT block chaining.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- None. Execution semantics, stats, and profiling output are unchanged.

## Impact

- Affected subsystems: emulator CPU/machine run loops, bus, timers, DMA
  (annotation commit only).
- Verification: CPU/GPU test ROMs, `ctest -R psx`, paired interpreter and
  game benches, clean-build budget. Expected below the 1.10x gate alone;
  lands only if paired measurement shows a real, non-noise gain.
