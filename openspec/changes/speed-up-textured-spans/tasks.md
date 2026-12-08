# Tasks

## 1. Profile textured spans

- [x] 1.1 Instrument textured span pixels by depth, plain/complex, flat/gouraud, and texture-window use; verify Crash and SotN are dominated by plain flat 8bpp and Rayman by flat 4bpp
- [x] 1.2 Record per-game pixel counts and average span lengths; verify Crash averages 16.3 pixels and SotN 128.0 pixels

## 2. Specialize the span writer

- [x] 2.1 Add a compile-time flat-color specialization; hoist the modulation color and skip the per-pixel `r/g/b` ramp
- [x] 2.2 Add a compile-time texture-window specialization; skip the mask/offset operations when the window is disabled
- [x] 2.3 Dispatch depth/plain/flat/window per span; verify plain flat 8bpp, 4bpp, and 16bpp all improve
- [x] 2.4 Add flat 4bpp, 8bpp, and 16bpp cases to `psx_bench --path raster`

## 3. Rejected experiments

- [x] 3.1 Pass `SpanParams` by reference to `draw_span`; verify gouraud raster regresses about 23% and keep the by-value copy
- [x] 3.2 Consider per-primitive 8bpp CLUT caching; reject it because the existing dependent CLUT load is L1-resident and spans are short

## 4. Verification and evidence

- [x] 4.1 Run `psx_test_gpu --manifest roms/tests/gpu_tests.txt`; verify 19/19 pass, including texture-window 15bpp/4bpp/8bpp/mask cases
- [x] 4.2 Run `ctest -R psx`; verify 20/20 pass
- [x] 4.3 Measure `psx_bench --path raster` with five alternating runs; verify flat textured cases improve 13.7-22.1%
- [x] 4.4 Run 10,000-field SotN and Crash with the JIT on; verify SotN raster improves 13.3% and total game time 6.8%, while Crash remains within host noise
- [x] 4.5 Run clang-format on the changed files; verify no formatting violations

## Workflow follow-up

- Archive the change with the profile, measurements, and rejected alternatives recorded.
