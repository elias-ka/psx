# Design

## Context

See `proposal.md`. `write_span_untextured` (`src/emulator/raster.cpp`)
hoists the plain case per span (line ~391: SSE2 flat fill and plain
Gouraud loop return early), but the generic loop (~431-460) tests
`p.flat` (ternary), `p.dither`, `p.semi` + `blend_semi` switch on
`semi_mode`, `p.mask_check`, `p.mask_set`, and `p.tag_dst` per pixel.
`write_span_textured_t<Depth, Plain, Flat, Window, RawMode, SemiMode,
DitherMode, MaskMode, TagMode>` is the existing precedent: mode
parameters are -1 (runtime), 0 (off), or >=1 (forced, semi encodes the
blend mode), instantiated only for dispatched combinations. Span state
is stack/arena-free (a `SpanParams` by value); no lifetime changes.

## Goals / Non-Goals

- Remove per-pixel tests for the measured-common complex untextured
  combinations; bit-identical pixels.
- Bounded instantiations (target <= 20); generic loop remains fallback.
- Non-goals: full flag matrix, mask/tag specialization, textured paths.

## Decisions

### D1 - Mode parameters mirroring the textured writer (template deviation)

Add `FlatMode`/`DitherMode`/`SemiMode` in the textured writer's
convention (-1 runtime; 0 off; SemiMode 1-4 selects blend mode 0-3
directly, deleting the `blend_semi` switch). This is the justified
template deviation: policy is span-invariant, dispatch happens once per
span, instantiation set is bounded by D2. One body serves generic and
specialized paths, so fixes cannot drift between copies.

### D2 - Dispatch only combinations the profile proves common

First task instruments span/pixel counts by (flat, dither, semi, mask,
tag) in a 3,000-field game run, as archived rasterizer designs did.
Dispatch arms cover only combinations with material pixel share,
expected: flat x {no-semi, semi0-3} x {dither on/off} = up to 20.
Mask/tag spans and anything unlisted keep the generic loop. If the
profile shows complex untextured below ~2% of raster pixels, stop after
instrumentation and record why.

### D3 - Measurement gate

Add flat-semi and flat-dither untextured cases to `psx_bench --path
raster` (they do not exist today; only plain Gouraud and solid rect are
benched untextured). Acceptance: >=5 alternating paired sessions,
candidate median >=1.10x on the new cases, existing cases within noise,
clean-build median within 1.10x. Golden-image suite must pass all
manifests (semi/dither/mask cases retained on generic path).

## Rejected Alternatives

- Full 160-combination matrix: rejected twice in archived designs for
  code size/I-cache; follow that precedent.
- Duplicate a second specialized pixel loop: drift risk between copies.

## Risks / Trade-offs

- [Forced mode diverges from generic] -> one-body template (D1) plus
  golden images for semi/dither/mask.
- [Complex share turns out negligible] -> D2 stop-gate before coding.
- [Instantiation bloat] -> <=20 arms; clean-build budget in D3.

## Migration Plan

Bench cases commit separately from the writer change; reverting the
writer restores the generic-only loop. No state/format migration.
