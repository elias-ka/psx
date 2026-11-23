# Tasks

## 1. Sampling

- [x] 1.1 Add a filter mode to `RasterState` and `Gpu` (preserved across a soft reset), copied in `make_raster_state`, and verify the build succeeds with the field defaulting to nearest.
- [x] 1.2 Add a bilinear path to `sample_texel` that reads the texel, its right, lower and lower-right neighbours through the existing page/CLUT resolution, blends them by the 8-bit fraction of the 16.16 coordinate, and returns zero when the containing texel is zero; verify `psx2_test_gpu` still passes (nearest path untouched).
- [x] 1.3 Pass the fractional coordinate and mode from `write_span_textured` into sampling, keeping the nearest path as a single fetch; verify the near-degenerate sliver harness still produces only valid texels in both modes.

## 2. Configuration

- [x] 2.1 Add `--filter nearest|bilinear` to `psx2`, default `bilinear` for the emulator, and verify `--help` lists it and an invalid value is rejected.
- [x] 2.2 Verify a game run with `--filter bilinear` shows smoothed textures and that `--filter nearest` reproduces the current hard-edged output.

## 3. Integration

- [x] 3.1 Run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` and verify all tests pass in both filter modes.
- [x] 3.2 Capture the Crash Bandicoot beach frame in both modes and verify the bilinear frame removes the single-texel green specks while the nearest frame is unchanged.
- [x] 3.3 Verify the golden-image suite output for `RenderTexturePolygon15BPP` and the rectangle tests is byte-identical to the pre-change dumps (the harness stays on nearest).

## Workflow follow-up

- Review the delta spec against the implemented behaviour, then archive the change.



