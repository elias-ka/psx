# Tasks

## 1. Profile the complex untextured path

- [x] 1.1 Temporarily instrument `write_span_untextured` span/pixel counters by (flat, dither, semi, mask, tag) combination; run a 3,000-field game workload with JIT on; verify the recorded table shows which combinations carry material pixel share
- [x] 1.2 Gate check: if complex untextured pixels are below ~2% of raster pixels, stop, record the table in `design.md`, and do not land the specialization; otherwise remove instrumentation and record the profile permanently in `design.md`

## 2. Add bench cases, then specialize

- [x] 2.1 Add flat-semi and flat-dither untextured cases to `psx_bench --path raster` in `src/tools/benchmark.cpp`; verify `cmake --build --preset x64-windows-rel --target psx_bench` succeeds and the new cases print rates; commit separately
- [x] 2.2 Add `FlatMode`/`DitherMode`/`SemiMode` parameters to the untextured span writer in `src/emulator/raster.cpp`, mirroring `write_span_textured_t` conventions (SemiMode encodes blend mode 0-3); verify the `psx` target builds
- [x] 2.3 Dispatch only the profile-proven combinations (<=20 arms) once per span from `write_span_untextured`; mask/tag and unlisted combinations keep the generic loop; verify `psx_test_gpu --manifest roms/tests/gpu_tests.txt` passes all manifests

## 3. Verification and evidence

- [x] 3.1 Run `psx_test_gpu --manifest roms/tests/gpu_tests.txt`; verify all manifests pass
- [x] 3.2 Run `ctest --test-dir out/build/x64-windows -R psx --output-on-failure`; verify all tests pass
- [x] 3.3 Run at least five alternating baseline/candidate `psx_bench --path raster` sessions (save pre-change binary first); verify new complex cases improve >=1.10x median and existing cases stay within noise
- [x] 3.4 Run three clean Release builds of the `psx` target before/after; verify post-change median within 1.10x of baseline per `BENCHMARK.md`
- [x] 3.5 Record profile table, paired medians, and outcome in `design.md`; run clang-format on changed files and verify no violations

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived result.
