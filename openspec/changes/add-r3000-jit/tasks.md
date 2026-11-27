# Tasks

## 1. Baseline and backend boundary

- [x] 1.1 Run `psx_bench --path both` and `--path nocache` on the documented ADDU workload and record the precise, scheduled, and nocache rates in `design.md`; verify the numbers are reproducible on the reference machine
- [x] 1.2 Add `jit_entry`, `hot`, and `jit_state` to `CachedBlock` and a null `JitBackend` table to `CodeCache`; build `psx_core` and verify `ctest --test-dir out/build/x64-windows -R psx` passes with no behavior change
- [x] 1.3 Add asmjit through CPM in `externals/`, add `PSX_BUILD_JIT` and the `psx_jit` target with a no-op backend, and verify configure and build with the option on and off
- [x] 1.4 Add `--jit=off|on|auto` to the CLI and session options; verify `psx --help`, `psx_bench --help`, and the existing tests

## 2. Scaffold and differential harness

- [x] 2.1 Expose `cpu_execute_cached_op` and the cold helpers from `cpu.cpp`; verify `psx_test` and the PeterLemon suite pass unchanged
- [x] 2.2 Implement the block prologue and epilogue, stack alignment, and the phase-1 body that calls the C handler for every op; verify one block matches `cpu_run_block` in a new differential test
- [x] 2.3 Add the differential mode that runs JIT and block interpreter from identical snapshots and compares full `Cpu` state and cycles; verify it passes on the existing block tests and reports a divergence when a test block is deliberately altered
- [x] 2.4 Add `psx_bench --path jit` and `--path all`; verify the report includes cycles, seconds, and rate for each path
- [x] 2.5 Run the PeterLemon manifest with `--jit=on` and verify 29/29 with no state or cycle divergence

## 3. ALU and control flow

- [x] 3.1 Lower shifts, ALU, logic, `lui`, and `slt`; verify the differential suite and `psx_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`
- [x] 3.2 Lower branches, jumps, `regimm`, and delay slots, including `jal`/`jalr` link ordering; verify the differential suite and the branch and delay-slot scenarios
- [x] 3.3 Lower `r0` handling and `jalr` target-before-link; verify a dedicated differential block
- [x] 3.4 Run the JaCzekanski CPU/GTE manifest with `--jit=on` and verify it passes
- [x] 3.5 Add JIT-on coverage for exception and delay-slot cases to the differential suite; verify `ctest -R psx`

## 4. Memory fast path

- [x] 4.1 Add the segment check and the RAM load/store fast path; verify that `0x20000000`, `0x40000000`, `0x60000000`, and `0xC0000000` fault in a differential test
- [x] 4.2 Route non-RAM, misaligned, and faulting accesses to the existing C helpers; verify the PeterLemon LOADSTORE test and the CPU suites
- [x] 4.3 Match fetch, data, and slow-path cycle accounting; verify cycle totals in the differential suite
- [x] 4.4 Implement `BLOCK_LOAD_IMMEDIATE`, `BLOCK_LOAD_DELAYED`, and `BLOCK_LOAD_CANCEL`, including the `LWL` and `LWR` merge bases; verify the load-delay differential scenarios
- [x] 4.5 Run `ctest --test-dir out/build/x64-windows -R psx --output-on-failure` with `--jit=on` and verify the CPU, GPU, and SPU suites pass

## 5. Hot tier, chaining, and benchmark

- [x] 5.1 Add the hot counter and compile threshold; verify cold blocks use `cpu_run_block` and hot blocks enter the JIT
- [x] 5.2 Add block chaining with inline IRQ and deadline checks; verify the watch-PC, interrupt, and device-boundary tests and a boot to the BIOS shell with `psx roms/SCPH1001.BIN --jit on`
- [x] 5.3 Retire the code arena on `code_generation` changes at a block boundary; verify flush, reset, mapping, and host-load tests execute no stale code
- [x] 5.4 Benchmark JIT versus block interpreter on ADDU and, manually when available, a game profile; record rates and compile counts, and verify the command is reproducible and not a CI timing gate
- [x] 5.5 Update `src/THIRD_PARTY_NOTICES.md` and the CLI help for asmjit and `--jit`; verify the documented commands run as written
- [x] 5.6 Skip the optional block-local register cache: the benchmark is block-bound and no game profile shows a memory-dependency bottleneck; revisit with a game profile

## Workflow follow-up

- Archive the change after the suite is green and the benchmark is recorded.
- Verify the archived `emulator/jit-execution` spec reflects the implemented behavior.
