# Tasks

## 1. Profile the complex path

- [x] 1.1 Instrument joint raw/semi/dither/mask/tag/flat/window combinations for textured spans; verify the common 4bpp complex configuration is flat, windowless, maskless, and tagless with semi/raw/dither varying
- [x] 1.2 Record pixel and span counts for the common combinations

## 2. Specialize the writer

- [x] 2.1 Add runtime/off/on mode parameters for raw, semi, dither, mask, and tag to `write_span_textured_t`
- [x] 2.2 Dispatch the flat, windowless, maskless, tagless 4bpp complex path through the eight raw/semi/dither combinations
- [x] 2.3 Add flat 4bpp semi and raw cases to `psx_bench --path raster`
- [x] 2.4 Keep the generic runtime path for other complex configurations

## 3. Verification and evidence

- [x] 3.1 Run `psx_test_gpu --manifest roms/tests/gpu_tests.txt`; verify 19/19 pass
- [x] 3.2 Run `ctest -R psx`; verify 20/20 pass
- [x] 3.3 Measure `psx_bench --path raster` with five alternating runs; verify 4bpp semi flat improves 15.2% and 4bpp raw flat 60.7%
- [x] 3.4 Run long game comparisons; verify no regression and record that the complex 4bpp share is below host noise
- [x] 3.5 Run clang-format on the changed files; verify no formatting violations

## Workflow follow-up

- Archive the change with the profile, measurements, and rejected alternatives recorded.
