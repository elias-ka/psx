# Tasks

## 1. Re-baseline uploads

- [ ] 1.1 Run `psx_bench --path transfers` on the current code and record upload/copy/fill `Mpx/s`; save the pre-change `psx_bench.exe` to `out/bench-baseline/`; verify the saved binary reproduces the recorded baseline
- [ ] 1.2 Gate check: if upload is already within ~20% of the copy rate (cursor change already fixed it), stop, record numbers in `design.md`, and do not land the pair store

## 2. Pair-store upload path

- [ ] 2.1 In `src/emulator/gpu.cpp`, latch mask-check/mask-set/tagged policy at `begin_upload` and dispatch `copy_word` on it (`copy_word_t<MaskCheck, MaskSet, Tagged>`); verify the `psx` target builds
- [ ] 2.2 Add the adjacent-pair fast path: no hold pending, pair inside the row, unmasked/untagged -> one u32 store spanning two halfwords, `cx += 2`; keep hold/masked/tagged paths operation-identical; verify `psx_test_gpu --manifest roms/tests/gpu_tests.txt` passes (upload, readback, mask manifests byte-identical)

## 3. Verification and evidence

- [ ] 3.1 Run `psx_test_gpu --manifest roms/tests/gpu_tests.txt`; verify all manifests pass
- [ ] 3.2 Run `ctest --test-dir out/build/x64-windows -R psx --output-on-failure`; verify all tests pass
- [ ] 3.3 Run at least five alternating baseline/candidate `psx_bench --path transfers` sessions; verify upload improves >=1.10x median and copy/fill cases stay within noise
- [ ] 3.4 Run three clean Release builds of the `psx` target before/after; verify post-change median within 1.10x of baseline per `BENCHMARK.md`
- [ ] 3.5 Record baseline/candidate medians and outcome in `design.md`; run clang-format on changed files and verify no violations

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived result.
