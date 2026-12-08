# Design

## Context

The software rasterizer writes 15-bit pixels directly into VRAM. Textured
spans sample VRAM through the texture page and CLUT, expand the 5-bit texel,
modulate it by the interpolated color, then pack the result. The existing
`Plain` template already removed dither, semi, mask, tag, and raw checks for
the common textured case.

The remaining per-pixel work included two runtime properties that are constant
for a span:

- `p.flat`: the color is constant, but the loop evaluated the flat/gouraud
  select and advanced `r/g/b` every pixel.
- The texture window: the mask/offset pair was applied even when the window was
  disabled.

## Game profile

Counters were added temporarily to `write_span_textured_t`, run on 3,000 fields
with the JIT on, then removed.

| Game | Depth | Pixels | Plain | Window | Flat | Avg span |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Crash | 8bpp | 86.7M | 83.7M | 39.2M | 84.9M | 16.3 |
| Crash | 4bpp | 3.3M | 0 | 0 | 2.4M | 24.1 |
| SotN | 8bpp | 168.8M | 168.8M | 0 | 168.8M | 128.0 |
| SotN | 4bpp | 47.6M | 3.5M | 0 | 47.6M | 179.7 |
| Rayman | 4bpp | 1.57M | 1.57M | 0 | 1.57M | 222.5 |
| Rayman | 8bpp | 0.43M | 0 (raw) | 0 | 0.43M | 12.3 |

Complex pixels are fewer: Crash has 2.1M semi and 6.3M dither pixels; SotN has
38.8M semi and 2.4M dither pixels, mostly in the 4bpp path.

## Decisions

### D1 - Template on flat color

`write_span_textured_t<Depth, Plain, Flat, Window>` uses `if constexpr (Flat)`
to read the modulation color from `p.r/g/b` directly and to skip the per-pixel
`r/g/b` ramp. The gouraud instantiation keeps the existing interpolation.

### D2 - Template on texture-window use

`sample_texel_4bpp_cached<Window>` and `sample_texel_depth<Depth, Window>` skip
the mask/offset operations when `Window` is false. `write_span_textured`
computes the window flag once per span and selects a no-window or window
instantiation.

### D3 - Keep the per-span dispatch shallow

The depth, plain, flat, and window combinations are selected by nested
`if`/`switch` at span granularity. The dispatch cost is amortized over the span;
Crash's 16-pixel average is the worst case. A compact template helper keeps the
dispatch readable.

## Measured result

`psx_bench --path raster`, median of five alternating runs, baseline versus
flat+window specialization:

| Case | Baseline | Candidate | Change |
| --- | ---: | ---: | ---: |
| textured 8bpp flat | 221.8 Mpx/s | 252.1 Mpx/s | +13.7% |
| textured 4bpp flat | 121.8 Mpx/s | 140.6 Mpx/s | +15.4% |
| textured 16bpp flat | 126.3 Mpx/s | 154.2 Mpx/s | +22.1% |
| textured 8bpp gouraud | 214.5 Mpx/s | 233.7 Mpx/s | +9.0% |
| textured 4bpp gouraud | 108.2 Mpx/s | 122.1 Mpx/s | +12.8% |
| textured 16bpp gouraud | 116.6 Mpx/s | 134.3 Mpx/s | +15.2% |

The gouraud cases also improve because the synthetic runs have no texture
window; the untextured gouraud case moved within host noise and its path was
not changed.

Long game runs, 10,000 fields with the JIT on:

| Workload | Baseline raster | Candidate raster | Change |
| --- | ---: | ---: | ---: |
| SotN | 15,094 ms | 13,091 ms | -13.3% |
| SotN total game | 26.48 s | 24.68 s | -6.8% |
| Crash raster | 9,956 ms | 9,579 ms | -3.8% |
| Crash total game | 32.49 s | 32.38 s | within noise |

`psx_test_gpu --manifest roms/tests/gpu_tests.txt` passes 19/19, including the
texture-window 15bpp/4bpp/8bpp/mask cases, and `ctest -R psx` passes 20/20.

## Rejected alternatives

- **Pass `SpanParams` by reference to `draw_span`.** The ~200-byte copy per
  triangle scanline looked wasteful, but the by-reference version regressed
  gouraud raster by about 23%: the by-value copy lets the inliner scalarize the
  fields instead of forcing the whole struct to memory.
- **Cache the 8bpp CLUT per primitive or span.** The 256-entry table is already
  L1-resident and the per-pixel CLUT load is the dependent operation; a local
  copy adds setup cost, especially for Crash's 16-pixel spans.
- **Template every complex flag.** Semi, dither, raw, mask, and tag combinations
  multiply the instantiation count for the minority of pixels. The existing
  runtime branches remain.

## Risks / Trade-offs

- The window flag is computed from four `TextureInfo` fields per span. That is
  a few instructions per span, not per pixel.
- The extra template instantiations increase rasterizer code size. The
  benchmark and game runs show no regression on the solid-fill path; the small
  solid-rect variation was within host noise.
- 4bpp CLUT caching already reads 16 entries once per span. The window
  specialization does not change that cache behavior.
