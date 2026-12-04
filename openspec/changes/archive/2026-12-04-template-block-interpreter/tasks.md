# Tasks

## 1. Baseline and paired measurement

- [x] 1.1 Build the current tree with the Release preset and run `psx_bench --path all --cycles 20000000` five times; record the scheduled, precise, and JIT medians plus min/max in `design.md`, verify a sixth run lands inside the recorded spread, and copy the baseline `psx_bench.exe` to a stable path with its hash recorded
- [x] 1.2 Time three clean Release builds of the `psx` target with `cmake --build --preset x64-windows-rel --target psx --clean-first`; record the median in `design.md` and verify the three times are within the documented build-host tolerance
- [x] 1.3 Add `tools/bench_interpreter_pairs.py` (Python standard library only) that alternates a baseline and candidate binary for a run count, prints both medians, min/max, and the ratio, and exits non-zero below the default 1.10x gate; verify it runs with the current binary as both baseline and candidate with `--min-ratio 0.9` and reports about 1.00x
- [x] 1.4 Document the paired command and the clean-build command in `BENCHMARK.md`; verify both documented commands run as written from Git Bash

## 2. Width and sign templates

- [x] 2.1 Replace the interpreter's runtime load/store width-sign switch with the six load and three store instantiations, keeping the alignment, fault, cycle, and sign-extension behavior of `ps1_docs/cpu/cpuspecifications.md`; verify the block-versus-single-step differential tests and `psx_test_cpu` pass
- [x] 2.2 Keep the `cpu_jit_load`/`cpu_jit_store` helper signatures and cold-caller behavior by dispatching once to the fixed instantiations; verify the JIT differential cases pass with fastmem on and off
- [x] 2.3 Add differential cases for `LB`, `LBU`, `LH`, `LHU`, `LW`, `SB`, `SH`, and `SW` at aligned, misaligned, RAM, BIOS, scratchpad, and device addresses; verify `psx_test` passes and each case compares value, fault state, and cycles
- [x] 2.4 Build `psx`, `psx_bench`, and the test binaries in Release and commit the template stage separately; verify no warnings from the changed files and the commit contains no local-state changes

## 3. Local-state block runner

- [x] 3.1 Add the stack-local `BlockState` and the sync helper that writes PC, cycle, pending-load, and written-mask state to `Cpu`; verify the full block differential suite passes with the runner still calling the existing handler switch
- [x] 3.2 Move the common ALU, shift, logic, immediate, branch, and jump ops onto `BlockState` while keeping the general register file in `Cpu::gpr`; verify registers, HI/LO, PC, `written_mask`, and cycles match single-step execution
- [x] 3.3 Keep COP0/COP1/COP2/COP3, multiply/divide, GTE, unaligned access, cache-flush, and device operations on the existing handlers with a state sync at each boundary; verify the corresponding differential cases pass
- [x] 3.4 Add a differential sweep that runs every cached `BlockOp` through the specialized path and compares the full `Cpu` snapshot after each op; verify `psx_test` passes and the sweep covers load-delay read/write, `LWL`/`LWR` merge, `r0`, branch delay slot, taken branch, device store, and each exception class
- [x] 3.5 Build the Release targets and commit the local-state stage separately; verify the full `ctest -R psx`, the PeterLemon CPU manifest, and the GPU and SPU manifests pass with the JIT on and off

## 4. Measurement and documentation

- [x] 4.1 Run the paired benchmark for at least five alternating baseline/candidate runs; verify the median scheduled rate is at least 1.10x the baseline and record the absolute rates and min/max spread in `design.md` and `BENCHMARK.md`
- [x] 4.2 Rerun the three clean core builds; verify the median is at most 1.10x the recorded pre-change median and record the instantiation list in `design.md`
- [x] 4.3 Run the documented ALU and game benchmarks on the candidate; verify the scheduled rate still meets the 75M cycles/s floor and the JIT and precise tiers do not regress beyond the recorded spread
- [x] 4.4 Verify the recorded instantiation set contains only the six loads, three stores, and block-runner variants, with no template parameter over `BlockOp`; record the check in `design.md`

## 5. Integration

- [x] 5.1 Build `psx`, `psx_sdl`, `psx_bench`, and all test binaries with the Release preset; verify no warnings from the changed files
- [x] 5.2 Run `ctest -R psx`, the PeterLemon CPU manifest, the GPU manifest, and the SPU manifests with the JIT on and off; verify every suite passes
- [x] 5.3 Verify the final tree changes only `src/emulator/cpu.cpp`, `src/emulator/cpu.h`, the block-cache files if needed, `src/tests/test_base.cpp`, `BENCHMARK.md`, `tools/bench_interpreter_pairs.py`, and the change's OpenSpec files
- [x] 5.4 Run `openspec validate template-block-interpreter --strict`; verify it passes before handing the change to review

## 6. Additional compile-time specialization

- [x] 6.1 Evaluate templated local-state load/store helpers for aligned `LB`, `LBU`, `LH`, `LHU`, `LW`, `SB`, `SH`, and `SW`; verify both an out-of-line memory handler and a fully inlined one regress to about 41M cycles/s, record the `BlockState` spill boundary, and keep memory on the synchronized width/sign-template path
- [x] 6.2 Add the bounded side-exit/no-side-exit runner variant and skip pending-load and exception work for non-memory local ops; verify the block differential sweep, trace blocks, and the opcode matrix pass
- [x] 6.3 Measure the paired ALU and game workloads again; verify the median ALU ratio reaches 1.130x, update the build-config paired floor to 1.12x, and record the result in `design.md` and `BENCHMARK.md`
- [x] 6.4 Build the full Release target set, run `ctest -R psx` and the CPU/GPU/SPU manifests with the JIT on and off, and commit the additional specialization stage separately

## Workflow follow-up

- Review the paired measurement and compile-time result, then archive the change with the implemented floors.
- Confirm the archived block-execution and build-config specs match the measured behavior.
