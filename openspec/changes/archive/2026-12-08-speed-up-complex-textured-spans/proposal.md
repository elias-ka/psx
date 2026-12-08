# Proposal

## Why

The complex textured-span path still branches on `raw`, `semi`, `dither`,
`mask`, and `tag` for every pixel. A common 4bpp configuration is flat, has no
texture window, no mask, and no tag; only the raw/semi/dither flags vary.

A representative 3,000-field sample from a game workload showed the 4bpp
complex pixels as 38.8M semi-only, 3.0M raw-only, and 2.4M dither-only, all
flat with no window, mask, or tag. The synthetic raster benchmark now includes
4bpp semi and raw cases so the path can be measured directly.

## What Changes

- Add compile-time mode parameters for raw, semi, dither, mask, and tag to the
  textured span writer. Each parameter is runtime (-1), forced off (0), or
  forced on (1).
- Dispatch the flat, windowless, maskless, tagless 4bpp complex path through the
  eight raw/semi/dither combinations.
- Add flat 4bpp semi and raw cases to `psx_bench --path raster`.

This is an internal rasterizer optimization with no guest-visible behavior
change; the change uses `skip_specs: true`.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- None. Texture values, modulation, blending, dithering, masks, tags, and
  framebuffer pixels are unchanged.

## Impact

- `src/emulator/raster.cpp`: textured span mode specialization.
- `src/tools/benchmark.cpp`: 4bpp semi/raw flat raster cases.
- Verification: the GPU golden-image suite and `ctest -R psx`.
