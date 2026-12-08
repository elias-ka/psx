# Tasks

## 1. Baseline: small-triangle raster bench

- [x] 1.1 Add 16 px-leg triangle cases to `psx_bench --path raster` in `src/tools/benchmark.cpp`: flat untextured, flat textured, and Gouraud untextured, with per-case pixel accounting so `Mtris/s` and `Mpx/s` stay correct for non-255 px triangles; verify with `cmake --build --preset x64-windows-rel --target psx_bench` and a `--path raster` run that prints all cases
- [x] 1.2 Record baseline small-triangle `Mtris/s` for the three new cases and save the pre-change `psx_bench.exe` aside for paired runs (`out/bench-baseline/`); verify the saved binary reproduces the recorded baseline
- [x] 1.3 Gate check: estimate setup share from the small-vs-255 px `Mtris/s` spread; if setup is negligible even at 16 px legs, stop here, record the numbers in `design.md`, and do not land the specialization

## 2. Policy-specialized triangle setup

- [x] 2.1 Templatize `setup_triangle` on `<bool Textured, bool Gouraud>` in `src/emulator/raster.cpp`: color gradients under `if constexpr (Gouraud)`, texture gradients and exact origins under `if constexpr (Textured)`, formulas and truncation unchanged; verify the `psx` target builds (`cmake --build --preset x64-windows-rel --target psx`)
- [x] 2.2 Derive `textured`/`gouraud` from primitive flags before setup in `draw_triangle` and dispatch once to `draw_triangle_t<Textured, Gouraud>` with exhaustive arms; carry the policy into `draw_span` so its policy branches compile away; verify `psx_test_gpu --manifest roms/tests/gpu_tests.txt` passes all manifests (flat, Gouraud, textured, textured-Gouraud polygons byte-identical)
- [x] 2.3 Commit the bench cases (1.1) and the rasterizer change (2.1-2.2) as separate small commits; verify with `git log --oneline -2` that each commit has a single purpose

## 3. Verification and evidence

- [x] 3.1 Run `psx_test_gpu --manifest roms/tests/gpu_tests.txt`; verify all manifests pass
- [x] 3.2 Run `ctest --test-dir out/build/x64-windows -R psx --output-on-failure`; verify all tests pass
- [x] 3.3 Run at least five alternating baseline/candidate `psx_bench --path raster` sessions; verify small flat untextured tris/s improves at least 1.10x median and existing large-triangle/solid-rect cases stay within noise; if the template does not beat a runtime-guard variant within noise, land the runtime guard instead per design.md D-rejected-alternative and record the outcome
- [x] 3.4 Run three clean Release builds of the `psx` target before/after; verify the post-change median is within 1.10x of baseline per `BENCHMARK.md`
- [x] 3.5 Record final baseline/candidate medians and the decision outcome in `design.md`; run clang-format on changed files and verify no formatting violations

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived result.
