# Proposal

## Why

The generic untextured span loop (`src/emulator/raster.cpp`,
`write_span_untextured`) re-tests flat color, dithering, the
semi-transparency blend switch, mask check/set, and tag writes for every
pixel. The plain case is already hoisted per span, but complex untextured
spans (semi-transparent or dithered flat/Gouraud polygons) pay all five
branches per pixel. The textured writer gained 15-61% synthetic from the
same bounded mode specialization; the untextured writer never received it,
and no profile counter yet measures how many pixels take the complex path.

## What Changes

- Instrument first: count complex untextured spans/pixels by flag
  combination in a game workload; proceed only if the share is material.
- Add `Flat`/`Dither`/`SemiBlend` compile-time mode parameters to the
  untextured span writer, mirroring `write_span_textured_t`; dispatch a
  bounded set of combinations once per span, generic loop unchanged as
  fallback for mask/tag and unhandled combinations.
- Add untextured complex cases (flat semi, flat dither) to
  `psx_bench --path raster`.

Internal optimization, no guest-visible change; `skip_specs: true`.
Out of scope: textured writers, VRAM transfers, line rasterizer.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- None. Pixel output, blending, dither, masks, and tags are unchanged.

## Impact

- Affected subsystem: emulator GPU rasterizer (`src/emulator/raster.cpp`),
  benchmark harness (`src/tools/benchmark.cpp`).
- Reference: `ps1_docs/gpu/render-polygon-commands.md`,
  `ps1_docs/gpu/rendering-attributes.md` (behavior unchanged).
- Verification: GPU golden-image suite, `ctest -R psx`, paired raster
  bench, clean-build budget.
