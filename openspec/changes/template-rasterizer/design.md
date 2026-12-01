# Design

## Context

See `proposal.md` for motivation. `raster.cpp` already dispatches textured
spans through `write_span_textured_t<Bilinear, Depth>`, so bilinear sampling and
4/8/16-bit texel unpacking are compile-time classes. The remaining per-pixel
cost is a set of span-wide runtime flags stored in `SpanParams`: `raw`, `semi`,
`dither`, `mask_check`, `mask_set`, and `tag_dst`. Each is constant for a span
but tested for every pixel. Hardware behavior stays as documented in
`ps1_docs/gpu/render-polygon-commands.md`,
`ps1_docs/gpu/rendering-attributes.md`, and `ps1_docs/gpu/misc.md`.

## Goals / Non-Goals

**Goals:**

- Remove the per-pixel flag tests for the common plain textured span.
- Keep pixel output identical to the generic writer.
- Keep the instantiation set bounded and reviewable.
- Establish paired raster throughput floors for the textured cases.

**Non-Goals:**

- No change to coverage, clipping, interpolation, texture sampling, modulation,
  dither, semi-transparency, mask, or tracing rules.
- No template instantiation per primitive or per flag combination.
- No untextured, line, or rectangle rewrite; those already have fast paths.

## Decisions

### D1 - One `Plain` template variant, not a flag matrix

`write_span_textured_t` gains a `bool Plain` parameter. `Plain` means the span
has no semi-transparency, dithering, mask check, mask set, tracing, or raw
modulation. The plain branch keeps texture modulation and the zero-texel
transparency test, but emits none of the optional-effect tests. The generic
branch keeps the existing code unchanged.

This adds six plain instantiations (2 bilinear × 3 depths) on top of the six
generic ones. A full matrix over every flag would be 64 combinations times the
depth/bilinear classes and would multiply code size for combinations that are
rare or dominated by blending work; that is rejected.

### D2 - Dispatch once per span

`write_span_textured` computes `plain` from the span flags and selects the plain
or generic template once, before the pixel loop. The per-scanline dispatch cost
is negligible against a full span; the per-pixel flag branches are what the
change removes. Effectful spans keep the generic writer exactly as before.

### D3 - Measurement

The existing `psx_bench --path raster` workload measures the span writers
directly. Acceptance alternates pre-change and post-change `psx_bench` binaries
on the same host for at least five runs and compares medians, because host
frequency moves the 4-bit rate by well over ten percent.

Measured with 15 alternating runs on the reference machine:

| Workload | Baseline | Candidate | Ratio |
| --- | ---: | ---: | ---: |
| Textured 4-bit | 86.7 Mpx/s | 102.3 Mpx/s | 1.180x |
| Textured 8-bit | 175.4 Mpx/s | 202.3 Mpx/s | 1.153x |
| Textured 16-bit | 100.2 Mpx/s | 107.1 Mpx/s | 1.069x |
| Gouraud | 282.9 Mpx/s | 283.4 Mpx/s | 1.002x |
| Solid rectangle | 9,781.5 Mpx/s | 11,223.2 Mpx/s | 1.147x |

The textured ratios move with host frequency; other 15-pair sessions measured
1.199x for 4-bit and 1.118x for 8-bit, and a seven-pair session measured 1.354x
for 8-bit. The floors are set to 1.10x for 4-bit and 8-bit and 1.04x for 16-bit
so they survive that variance. The 16-bit path gains least from the flag
removal because it has no CLUT indirection; the 4-bit and 8-bit paths remove
both the sample and flag branches. Gouraud and solid rectangles are unchanged
within host noise, and solid rectangles can also move with host cache state.

## Risks / Trade-offs

- [Specialized and generic pixel output diverge] → The GPU golden-image suite
  covers plain, semi, mask, dither, and texture-window cases; run all 19
  manifests before committing.
- [Code bloat hurts instruction cache] → Only six plain instantiations are
  added; effectful spans stay on the shared generic body.
- [Host noise hides a regression] → Use alternating paired runs and report
  medians plus min/max; keep the Gouraud and solid-rectangle non-regression
  scenarios.
- [Plain path slowly drifts from generic behavior] → Keep both branches in one
  template, sharing texture sampling, modulation, and the zero-texel test, and
  cover the plain cases in the reference suite.

## Migration Plan

Land as one commit. Reverting `raster.cpp` restores the generic-only dispatch;
no state, CLI, or save-format migration is involved.

## Open Questions

None that affect the specs, approach, or task breakdown.
