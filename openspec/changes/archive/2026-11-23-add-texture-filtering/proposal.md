# Proposal

## Why

Textures are sampled with nearest-neighbour, so magnified texels show hard square
edges and single-texel outliers (a stray palette entry, a one-texel texture
feature) read as isolated specks. Bilinear filtering averages the four texels
around the sample point and removes both effects, at the cost of a softer image
that no longer matches hardware exactly.

## What Changes

- Add a texture filter mode to GPU sampling: `nearest` (current, hardware
  behaviour) and `bilinear` (average four texels by the fractional part of the
  texture coordinate).
- Bilinear keeps the transparency rule of the sampled texel: the top-left texel of
  the four decides whether the pixel is drawn, so filtered edges do not bleed
  colour from transparent texels.
- Add a `--filter nearest|bilinear` option; the emulator defaults to `bilinear`
  and `nearest` restores hardware-exact output.
- Keep the test harness and golden-image paths on `nearest`: the filter is a
  presentation choice, so the reference comparisons must not see it.

Out of scope: framebuffer upscaling or post-process filtering (the frontend
already presents at whole-number scale), anisotropic or mipmapped filtering, and
any change to the dither or blend maths.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/gpu`: sampling gains an optional filter mode; the existing sampling
  requirements describe the unfiltered mode and stay authoritative for it.

## Impact

- `src/v2/raster.{h,cpp}`: sampling takes the filter mode and blends four texels.
- `src/v2/gpu.{h,cpp}`: a filter-mode field that survives a soft reset.
- `src/v2/main.cpp`: the CLI option and its default.
- No effect on `psx2_test_gpu` coverage or the PeterLemon references, which run
  with `nearest`.
