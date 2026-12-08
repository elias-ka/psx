# Proposal

## Why

Triangle setup in the software rasterizer computes every attribute gradient
unconditionally: 6 signed 64-bit color divisions and 6 texture divisions
(4 texture gradients plus 2 exact texture origins) per triangle
(`src/emulator/raster.cpp` `setup_triangle`). The flags that decide whether
those gradients are consumed — `textured` and `gouraud` — are only derived
after setup returns, and `draw_span` reads the color gradients only for
Gouraud triangles and the texture gradients only for textured triangles.
A flat untextured triangle therefore pays 12 divisions whose results are
never read. Division is the most expensive scalar operation in setup
(tens of cycles each), and the waste is billed per primitive, so it grows
with triangle count rather than pixel count; archived game profiles show
small triangles are common (Crash averages 16.3 px spans).

The existing raster benchmark uses large (255 px) triangles, which amortize
setup to under 1% of span time, so the setup cost is currently unmeasured.
The first task of this change is a small-triangle bench case that makes the
waste visible and becomes the paired-measurement gate for the fix.

## What Changes

- Add a small-triangle case to `psx_bench --path raster` (flat untextured
  and flat textured small triangles) and measure the current baseline.
- Specialize triangle setup and drawing on the `textured`/`gouraud` policy:
  `setup_triangle` computes only the gradient groups the primitive consumes,
  dispatched once per primitive from `draw_triangle`. Flat untextured
  triangles compute no gradients; flat textured triangles compute only
  texture gradients; Gouraud untextured triangles compute only color
  gradients; textured Gouraud triangles compute all.
- Keep the generic computed values bit-identical: gradients that are
  computed use the same formulas, denominators, and truncation as today.

This is an internal rasterizer optimization with no guest-visible behavior
change; the change uses `skip_specs: true`.

Out of scope: untextured complex-span specialization, VRAM upload/copy
speedups, textured span writers (already specialized), per-row edge walking,
and any change to coverage, clipping, interpolation math, or pixel output.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- None. Triangle coverage, attribute interpolation, texture sampling, and
  framebuffer pixels are unchanged.

## Impact

- Affected subsystem: emulator GPU rasterizer (`src/emulator/raster.cpp`),
  with the benchmark harness (`src/tools/benchmark.cpp`) for measurement.
- Hardware behavior reference: `ps1_docs/gpu/render-polygon-commands.md`
  and `ps1_docs/gpu/rendering-attributes.md` (unchanged behavior; cited so
  the interpolation contract stays explicit).
- No API, save-format, or guest-visible changes. No new dependencies.
- Verification: GPU golden-image suite, `ctest -R psx`, paired
  `psx_bench --path raster` runs against the pre-change binary, and the
  clean-build-time budget in `BENCHMARK.md`.
