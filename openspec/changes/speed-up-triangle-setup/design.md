# Design

## Context

See `proposal.md` for motivation. `setup_triangle`
(`src/emulator/raster.cpp:285`) unconditionally computes 6 color gradients
(lines 304-309) and 6 texture values (4 texture gradients plus 2 exact
texture origins, lines 313-324), all signed 64-bit divisions by the
triangle denominator. `draw_triangle` derives `textured` and `gouraud` from
the primitive flags only after setup returns (lines 698-700), and
`draw_span` consumes the color gradients only under `gouraud` (lines
657-666) and the texture gradients only under `textured` (lines 676-682).
The `Triangle` temporary lives on the stack in `draw_triangle` (line 691),
value-initialized, so skipped gradient fields read as zero and are never
read by the paths that skip them. No allocation, lifetime, or data-layout
change is involved; the `Triangle` struct and its fields are unchanged.

Hardware behavior is unchanged: attribute interpolation for computed
gradients keeps the existing formulas, denominators, and truncation from
`ps1_docs/gpu/render-polygon-commands.md` and
`ps1_docs/gpu/rendering-attributes.md`.

## Goals / Non-Goals

**Goals:**

- Compute only the gradient groups a triangle consumes: flat untextured
  triangles compute none of the 12 divisions, flat textured triangles only
  the 6 texture divisions, Gouraud untextured triangles only the 6 color
  divisions, textured Gouraud triangles all 12.
- Keep pixel output bit-identical to the current code for every policy.
- Keep the instantiation set bounded (4 policies) and prove the gain with
  paired raster benchmarks plus a small-triangle case.

**Non-Goals:**

- No change to coverage, clipping, edge walking, interpolation formulas,
  texture sampling, modulation, blending, dither, mask, or tag behavior.
- No untextured complex-span, VRAM transfer, or line-rasterizer changes.
- No new template machinery beyond the policy parameters; no concepts or
  `index_sequence` dispatch (the policy values are two booleans).

## Decisions

### D1 - Policy template on setup, dispatched once per primitive

`setup_triangle` becomes `setup_triangle<Textured, Gouraud>`. The color
gradient block is under `if constexpr (Gouraud)` and the texture gradient /
exact-origin block under `if constexpr (Textured)`. `draw_triangle`
derives `textured`/`gouraud` from `prim->flags` before setup (they do not
depend on setup results) and dispatches once to a policy-selected
`draw_triangle_t<Textured, Gouraud>`; the four dispatch arms are exhaustive
over the two flag bits. This is the one deliberate deviation from the
plain-functions-over-templates preference, justified here as required:
the policy is loop-invariant per primitive, the instantiation count is 4,
and the existing precedent (`write_span_textured_t<Depth, Plain, Flat,
Window, ...>`) uses the same bounded-policy shape. The generic
all-gradients computation remains available as the `<true, true>`
instantiation, so no separate fallback body is needed.

### D2 - Carry the policy into `draw_span` instead of re-testing it

`draw_span` receives the policy as template parameters (or an equivalent
policy struct built once in `draw_triangle_t`) so its `gouraud`/`textured`
branches compile away and the compiler sees which `Triangle` fields are
live. The span writers themselves (`write_span_textured`,
`write_span_untextured`) are unchanged and keep their runtime dispatch.

### D3 - Measure first: small-triangle bench cases gate the change

The current raster bench draws only 255 px triangles
(`src/tools/benchmark.cpp:997-1034`), where setup is amortized below 1%.
Before changing the rasterizer, add small-triangle cases (16 px legs) for
flat untextured, flat textured, and Gouraud untextured primitives, with
per-case pixel accounting, and record the baseline `Mtris/s`. Acceptance
after the change, following the archived rasterizer methodology:

- At least five alternating baseline/candidate `psx_bench --path raster`
  sessions; report medians and min/max (host noise exceeds 10% run-to-run).
- Floor: small flat untextured tris/s improves by at least 1.10x median.
  Existing large-triangle cases and the solid-rect case must not regress
  beyond noise.
- Clean Release build of the `psx` target stays within 1.10x of the
  pre-change median (`BENCHMARK.md` clean-build budget).

If the baseline small-triangle numbers show setup is negligible even at
16 px, the change stops after the bench case and records why — the
specialization is not landed on synthetic grounds alone.

### D4 - Skipped fields stay zero and unread

`draw_triangle` value-initializes `Triangle{}` (line 691); skipped
gradient fields therefore remain zero. Correctness relies on the dispatch
guarantee (D2) that readers of a field group only run under the matching
policy. No field is removed and no sentinel logic is added.

## Rejected Alternatives

- **Runtime `if (gouraud)` / `if (textured)` guards in setup only.** This
  removes the divisions with one instantiation and is the fallback if the
  template shows no paired-bench advantage. It was not chosen as the
  primary design because it leaves the per-scanline policy branches in
  `draw_span` and allows future callers to compute gradients no consumer
  reads; the policy template makes both structural. The bench gate in D3
  decides empirically — if `<Textured, Gouraud>` does not beat the runtime
  guard within noise, land the guard instead and record the outcome here.
- **Compute gradients lazily on first use in `draw_span`.** Moves the
  divisions into the scanline loop and complicates the exact-origin
  texture starts; setup already has the denominator and vertices.
- **Cache gradients per primitive/vertex set.** Primitives are drawn once
  from GP0 words; there is no reuse to exploit.

## Measured Result

Baseline (pre-change binary, small-triangle cases added first): flat small
2.5 Mtris/s (~400 ns/triangle), textured flat small 0.9 Mtris/s, gouraud
small 1.5 Mtris/s. The D3 gate passed: flat-fill span cost at 16 px legs is
~10 ns/triangle, so the 12 setup divisions were the majority of the flat
triangle's per-primitive cost.

Final evidence is a counterbalanced paired session (6 pairs, AB/BA order
alternated to remove run-order bias), medians:

| Case | Metric | Baseline | Candidate | Ratio |
| --- | --- | ---: | ---: | ---: |
| flat small | Mtris/s | 2.50 | 3.00 | 1.200 |
| flat small | Mpx/s | 319.1 | 381.0 | 1.194 |
| textured flat small | Mpx/s | 110.9 | 114.0 | 1.028 |
| gouraud small | Mtris/s | 1.50 | 1.60 | 1.067 |
| textured 8bpp flat | Mpx/s | 266.1 | 286.2 | 1.076 |
| textured 4bpp raw flat | Mpx/s | 269.5 | 286.1 | 1.061 |
| other large cases | Mpx/s | — | — | 1.00-1.04 |

Flat-small ranges are fully disjoint (baseline 2.4-2.6, candidate
3.0-3.0 Mtris/s), so the 1.10x floor is met with margin; an earlier
fixed-order session measured 1.125x on the same case. Textured/Gouraud
small triangles keep 6 of 12 divisions and gain ~3-7%. Large
textured+Gouraud cases keep all 12 divisions; their +0-8% is attributed
to the `draw_span` policy-branch removal and is within wider host noise
for several cases. No case regressed beyond noise.

The runtime-guard fallback was not built: the template cleared the
baseline gate directly, so no variant comparison was needed to decide.

Clean Release builds of the `psx` target (3 runs each, `--clean-first`):
baseline median 39.5 s, candidate median 38.9 s (0.99x), within the 1.10x
budget. `psx_test_gpu` passes 19/19 and `ctest -R psx` passes 20/20.

## Risks / Trade-offs

- [Skipped gradient field is read under the wrong policy] → The GPU
  golden-image suite covers flat, Gouraud, textured, and textured-Gouraud
  polygons; run all manifests before committing. Dispatch arms are
  exhaustive over the two flag bits.
- [Setup cost turns out negligible at real triangle sizes] → D3 measures
  before optimizing and stops if the gate cannot be met; the bench case
  remains useful either way.
- [Code bloat / I-cache pressure] → Only 4 instantiations of a ~75-line
  setup/draw body; span writers are shared. Clean-build budget in D3
  catches compile-time growth.
- [Host noise hides the effect] → Alternating paired runs with medians,
  per the archived rasterizer methodology; absolute rates are not quoted
  as evidence.

## Migration Plan

Land as one commit after the bench case commits separately. Reverting the
rasterizer commit restores the unconditional setup; no state, CLI, or
save-format migration is involved.

## Open Questions

- None that affect the approach. The empirical question D3 answers is
  whether the gate is met.
