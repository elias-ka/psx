# Design

## Context

`write_span_textured_t` already specializes `Depth`, `Plain`, `Flat`, and
`Window`. The remaining complex path checks `p.raw`, `p.semi`, `p.dither`,
`p.mask_check`, `p.mask_set`, and `p.tag_dst` in the pixel loop.

## Profile

A 3,000-field run with the JIT on was instrumented temporarily. The 4bpp
complex pixels were:

| Flags | Pixels | Spans | Average span |
| --- | ---: | ---: | ---: |
| semi, flat | 38.8M | 182,416 | 213 |
| raw, flat | 3.0M | 31,344 | 96 |
| dither, flat | 2.4M | 22,500 | 106 |

All of them had no texture window, mask, or tag. Another workload used
semi+dither and dither on 4bpp, and a small number of non-flat spans; those
keep the generic path.

## Decisions

### D1 - Mode parameters instead of a second loop

The template gains `RawMode`, `SemiMode`, `DitherMode`, `MaskMode`, and
`TagMode`:

- `-1` keeps the runtime `p.<flag>` value, so the existing generic
  instantiation is unchanged.
- `0` forces the flag off and removes the branch.
- `1` forces it on.

`MaskMode` is a bit mask: bit 0 is mask-check, bit 1 is mask-set. `TagMode`
forces tag writes off or on. This lets one body serve both the generic and
specialized paths without duplicating the pixel loop.

### D2 - Target the common general configuration

`write_span_textured_4bpp_flat` handles `Depth == 0`, complex, flat, no window,
no mask, and no tag, dispatching the eight raw/semi/dither combinations. The
condition is based on texture properties, not a specific game or primitive.

Other complex configurations keep the generic runtime path. Templating every
depth and every mask/tag combination would produce too many instantiations for
a minority of pixels.

## Measured result

`psx_bench --path raster`, median of five alternating runs:

| Case | Baseline | Candidate | Change |
| --- | ---: | ---: | ---: |
| textured 4bpp semi flat | 94.9 Mpx/s | 109.3 Mpx/s | +15.2% |
| textured 4bpp raw flat | 172.5 Mpx/s | 277.2 Mpx/s | +60.7% |

The other raster cases moved within host noise. The solid-rect path was not
changed and stayed within its normal spread.

Long 10,000-field runs showed no regression, but the complex 4bpp share is a
minority of textured pixels, so the game-level change is below host variance.
The synthetic semi/raw cases isolate the changed path and show the improvement.

`psx_test_gpu --manifest roms/tests/gpu_tests.txt` passes 19/19 and
`ctest -R psx` passes 20/20.

## Rejected alternatives

- **Template every depth and flag combination.** The code-size increase and
  I-cache pressure are not justified by the minority of complex pixels; the
  targeted 4bpp dispatch covers the common general configuration.
- **Split into a separate specialized pixel loop.** This duplicates the
  modulation, dither, blend, mask, and tag logic and makes future fixes easy to
  miss. Mode parameters keep one source of truth.

## Risks / Trade-offs

- The specialized path requires no window, mask, or tag. Spans with those
  properties fall back to the generic runtime path.
- Forcing a flag off is only safe because the dispatch condition checked the
  corresponding runtime flag. The eight combinations are exhaustive for the
  target condition.
- `MaskMode` and `TagMode` remain runtime for the generic path; no behavior is
  changed for spans outside the target condition.
