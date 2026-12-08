# Tasks

## 1. Re-baseline uploads

- [x] 1.1 Run `psx_bench --path transfers` on the current code and record upload/copy/fill `Mpx/s`; save the pre-change `psx_bench.exe` to `out/bench-baseline/`; verify the saved binary reproduces the recorded baseline
- [x] 1.2 Gate check: if upload is already within ~20% of the copy rate (cursor change already fixed it), stop, record numbers in `design.md`, and do not land the pair store

## 2. Pair-store upload path

- [x] 2.1 In `src/emulator/gpu.cpp`, hoist the mask policy test out of the per-halfword loop to once per word in `copy_word` (template variants assessed unnecessary: the pair store is the win, per design D1); verify the `psx` target builds
- [x] 2.2 Add the adjacent-pair fast path: no hold pending, pair inside the row and inside VRAM width, unmasked -> one u32 store spanning two halfwords (plus tag pair when tagged), `cx += 2`; keep hold/masked paths operation-identical; verify `psx_test_gpu --manifest roms/tests/gpu_tests.txt` passes (upload, readback, mask manifests byte-identical) and `--path transfers` straddle/flush checks pass

## 3. Verification and evidence

- [x] 3.1 Run `psx_test_gpu --manifest roms/tests/gpu_tests.txt`; verify all manifests pass
- [x] 3.2 Run `ctest --test-dir out/build/x64-windows -R psx --output-on-failure`; verify all tests pass
- [x] 3.3 Run at least five alternating baseline/candidate `psx_bench --path transfers` sessions; verify upload improves >=1.10x median and copy/fill cases stay within noise
- [x] 3.4 Run three clean Release builds of the `psx` target before/after; verify post-change median within 1.10x of baseline per `BENCHMARK.md`
- [x] 3.5 Record baseline/candidate medians and outcome in `design.md`; run clang-format on changed files and verify no violations

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived result.
