# Tasks

## 1. CPU model

- [x] 1.1 Add the code-word and tag arrays to `Cpu`; `cpu_reset` clears them
  with the existing `mem_zero`.
- [x] 1.2 Add the BCC-decoded isolated read/write helpers and route
  `load_bus`/`store_bus` through them.
- [x] 1.3 Apply the load width extraction and sign extension to isolated
  reads; write the whole register value for isolated stores.
- [x] 1.4 Clear `bus->fault` on isolated accesses so a stale fault from an
  earlier access cannot leak into the next check.

## 2. JIT

- [x] 2.1 Route isolated loads and stores in `emit_memory` to the checked slow
  path and remove `emit_isc_skip`.
- [x] 2.2 Keep the constant-address fast path only when isolation is clear and
  emit a self-contained slow branch otherwise.

## 3. Validation

- [x] 3.1 Build every target and run `ctest --test-dir out/build/x64-windows -R
  psx --output-on-failure`.
- [x] 3.2 Run `./out/build/x64-windows/bin/psx_test_peterlemon --manifest
  roms/tests/peterlemon_cpu_tests.txt`.
- [x] 3.3 Run `openspec validate isolate-cache-accesses`.

Hardware behavior here is validated by the build and the existing CPU/JIT
differential checks; no new hardware unit tests were added, per `AGENTS.md`.
