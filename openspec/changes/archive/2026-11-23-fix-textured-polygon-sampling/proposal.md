# Proposal

## Why

Textured polygons sample the wrong texel on a fraction of their pixels. In Crash
Bandicoot this shows up as isolated black and green pixels scattered over the
sand, cliffs, and sky, plus thin one-pixel streaks on stretched surfaces (the
title logo and the intro cinematic both show them).

The v2 GPU rasterizer evaluates interpolated attributes at the pixel *centre*
(`2 * x + 1` in `plane_value`, `src/v2/raster.cpp`), then truncates the 8.8 result
to a texel index. The hardware reference captures show the polygon texcoord is
evaluated at the pixel's integer position instead. On a 1:1 texture mapping the
two agree, which is why rectangles and the existing 1:1 tests are pixel-exact;
once a polygon scales its texture (a 4:3 mapping is enough) the half-texel offset
crosses a texel boundary and the sampled texel changes. When the shifted texel is
a different colour the pixel is wrong, and when it is texel zero the pixel is
skipped and the stale background shows through.

## What Changes

- Evaluate texture coordinates at the integer pixel position rather than the
  pixel centre when rasterizing polygons, matching hardware and the rectangle
  path.
- Advance the Gouraud colour ramp for every pixel in a textured span, including
  pixels whose texel is zero, so a transparent texel no longer desynchronises the
  remainder of the span.
- Remove the accumulated truncation error from per-pixel texture stepping so the
  sampled texel does not drift across a long span.
- Record the hardware evidence for the texcoord sampling point in the GPU spec so
  the behaviour is testable instead of implied.
- Add an opt-in GPU command trace with per-pixel writer tags so a stray pixel can
  be traced back to the exact GP0 packet that drew it.
- Fix the second, still-unexplained source of the stray black and green dots.
  The trace run shows the dots are pixels **no command wrote at all**: the GP0
  clear leaves them black, and on the beach level the cleared layer behind the
  ground shows through as black or green. They sit at interior polygon edges that
  land exactly on an integer column, where the left polygon's exclusive right
  bound and the right polygon's floor left bound both skip the column. The
  sampling fix is verified against the hardware references (751 -> 27 structure
  mismatches), but this fill-rule gap is separate and must be fixed against
  hardware evidence, not guessed.

Out of scope: the semi-transparency modes, dither matrix, CLUT decoding, texture
window arithmetic, the quad split, and colour interpolation, which keeps its
current pixel-centre evaluation until a Gouraud hardware reference shows it must
move too. The trace is a diagnostic tool, not a compatibility feature: it is off
by default and does not change emulated behaviour.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/gpu`: the polygon interpolation and textured sampling requirements
  now specify where a polygon's texture coordinates are evaluated and that the
  Gouraud ramp advances across skipped texels. The second-cause fix adds whatever
  requirement its diagnosis establishes.

## Impact

- `src/v2/raster.cpp` (rasterizer: span setup, textured span loop).
- `src/v2/raster.h` / `src/v2/gpu.h` for the optional per-pixel writer tags.
- `src/v2/gpu.cpp` (command trace) and `src/v2/main.cpp` (trace options).
- Hardware reference: `ps1_docs/gpu/render-polygon-commands.md`,
  `ps1_docs/gpu/rendering-attributes.md`, `ps1_docs/gpu/misc.md`. The docs do not
  state the texcoord sampling point; the behaviour is taken from the hardware
  reference images in `roms/tests/PeterLemon-PSX/GPU/`.
- Verification reuses the existing GPU golden-image suite
  (`psx2_test_gpu --dump`), which showed 751 structure mismatches for
  `RenderTexturePolygon15BPP` against hardware before the sampling fix while
  every rectangle and the untextured polygon test matched exactly.
