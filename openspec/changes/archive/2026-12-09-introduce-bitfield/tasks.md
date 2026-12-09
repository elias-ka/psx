# Tasks

## 1. BitField core

- [x] 1.1 Spike: verify in a scratch translation unit (outside the repo) that a `BitField` view in a union is compatible with the arena `push_*` lifetime helpers and record which trait assertions hold (`is_trivially_copyable`, copy-construction, deleted copy-assignment) on the x64-windows preset; verify by compiling under the preset flags and noting the result before 1.2 fixes the header's assertion set
- [x] 1.2 Implement `src/core/bit_field.h` per the `core/bit-field` spec and design (implicit conversion, masked assignment, deleted copy-assignment, signed sign-extension, enum-backed storage, range `static_assert`s); verify `cmake --build --preset x64-windows-rel --target psx_test` succeeds
- [x] 1.3 Add unit tests for the spec scenarios (extraction/insertion, field isolation, overwide truncation, signed values, enum round-trip, deleted copy-assignment trait check) to the foundation tests in `src/tests/test_base.cpp`; verify `ctest --test-dir out/build/x64-windows -R psx_test --output-on-failure` passes

## 2. CachedOp packing

- [x] 2.1 Restructure `CachedOp` into `aux` plus two viewed `u32` words per the design's field table, remove the `reads` field and compute the mask on demand in JIT liveness via `op_reads_reg`, replace whole-struct op assignments with `mem_copy`, add `sizeof(CachedOp) == 12` and `sizeof(CachedBlock) == 448` assertions, and re-check touched files for `auto` field copies; verify `cmake --build --preset x64-windows-rel --target psx_cli psx` succeeds
- [x] 2.2 Run the CPU regression suites unchanged; verify `./out/build/x64-windows/bin/psx_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt` and the `psx_test_cpu` target under ctest pass

## 3. JIT registry packing

- [x] 3.1 Pack `JitCallsite` small fields and `JitSpan` size/counts per the design (20 B / 24 B), add overflow rejection (`code_size`, `emit.count`) that falls back to interpreter execution like the existing capacity check, replace `site = {}` with `mem_zero` and span assignment with `mem_copy`, and add size assertions; verify `cmake --build --preset x64-windows-rel --target psx_cli psx` succeeds
- [x] 3.2 Run the full test pass for the JIT path; verify `ctest --test-dir out/build/x64-windows -R psx --output-on-failure` passes including JIT differential coverage in the CPU suites

## 4. Integration verification

- [x] 4.1 Bench spot-check: run `psx_bench` in interpreter and JIT modes before/after on the same scenario and record the deltas; verify no regression beyond run-to-run noise (JIT mode reads ops only at compile time, so it should be unchanged)
- [x] 4.2 Manual spot-check: launch a disc game in the windowed build and confirm Task Manager working set dropped by roughly the block-cache delta (~3 MiB) versus pre-change; verify by comparing before/after readings at the same scene

## Workflow follow-up

- Archive the change after review once implementation is complete and verified.
- Propose the device-register `BitField` sweep as a separate follow-up change.
