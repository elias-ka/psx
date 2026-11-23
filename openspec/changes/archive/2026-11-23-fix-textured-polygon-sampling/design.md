# Design

## Context

See `proposal.md` for motivation. Current state in `src/v2/raster.cpp`:

- `setup_triangle` builds the affine planes for r/g/b/u/v from the three vertices
  and stores each gradient as an 8.8 fixed-point step (`gradient_x`,
  `gradient_y`, integer division that truncates toward zero).
- `draw_span` seeds the span from `plane_value`, which evaluates the plane at
  `2 * x + 1 - 2 * ax` and `2 * y + 1 - 2 * ay`, i.e. the pixel centre.
- `write_span_textured` / `write_span_untextured` then step the attribute by the
  gradient once per pixel.
- `draw_rect` samples its texture at `u0 + (x - x0)` / `v0 + (y - y0)`, i.e. the
  pixel position, and matches the hardware references exactly.

Hardware evidence gathered while investigating (all from
`roms/tests/PeterLemon-PSX/GPU/`, comparing our `psx2_test_gpu --dump` VRAM image
against the shipped reference PNG by coverage mask):

| case | structure mismatches vs hardware |
| --- | --- |
| every rectangle test (4bpp/8bpp/15bpp, window, mask) | 0 |
| `RenderPolygon16BPP` (flat) | 0 |
| `RenderTexturePolygon15BPP` | 751 |

The 751 are one-row shifts at texture-defined boundaries. Example:
`TexTriBlendAlpha` maps a 48-pixel-tall triangle to `v = 0..64` (4/3 texel per
pixel). At `y = 79` the pixel position gives `v = 62.67` (texel 62, opaque,
hardware draws it) while the pixel centre gives `63.33` (texel 63, transparent,
we skip it), which is exactly the 16-pixel run missing at `y = 79` in the diff.
The same primitive translated by +96 reproduces the second 16-pixel run.

`ps1_docs/gpu/render-polygon-commands.md` and
`ps1_docs/gpu/rendering-attributes.md` describe the commands and the texture
window but do not state where the texcoord is evaluated, so the behaviour is
pinned to the hardware reference images rather than a doc paragraph. Record that
as a hardware assumption, not as doc-derived fact.

## Goals / Non-Goals

**Goals:**

- Polygon texture sampling selects the same texel as hardware for scaled mappings.
- No accumulated texture-coordinate drift along a span.
- A zero texel no longer perturbs later shading in the same span.
- No per-pixel allocation, no new state on the hot path, no change outside
  `src/v2/`.

**Non-Goals:**

- The polygon fill rule, edge rejection, and the quad split (the reference suite
  still tolerates ~730 one-pixel edge differences there; they are a separate
  fill-rule question and out of scope here).
- Semi-transparency, dither, modulation, CLUT decoding, texture window arithmetic.
- Moving Gouraud *colour* sampling to the pixel position (see Decisions).
- Cycle or timing accuracy; PS1 timing is not modelled per pixel.

## Decisions

**1. Evaluate texture coordinates at the pixel position, keep colours at the
pixel centre.**

`plane_value` is shared by colours and texcoords, so the change is applied to the
textured path only: seed `p.u`/`p.v` from a variant that uses `2 * x - 2 * ax`
and `2 * y - 2 * ay`, and step from there. Colours keep the existing centre
evaluation.

Why: the hardware references are decisive for texcoords and ambiguous for
colours (`RenderPolygon16BPP` is flat-shaded, so it cannot distinguish). Moving
colours too would be an unverified change on the same lines; a half-step of a
colour gradient is below one 5-bit quantum in almost every real case. Where a
Gouraud reference becomes available, this is a one-line follow-up.

Alternative considered: keep the centre and change the truncation to rounding.
That reproduces the same result for the failing case but is not what the
rectangle path (known good) does, and it would still drift; rejected.

**2. Step texture coordinates in 16.16 fixed point from an exact top-left origin.**

Store the u/v gradients in 16.16, evaluate the plane exactly (one division per
triangle) at the triangle's top-left corner `(x_min, y_min)`, and step from there
along the scanline. The gradient truncation error then accumulates from the same
place the hardware span walker grows it — the top scanline and the left edge —
instead of from the primitive's first vertex.

The measurements pin this down. Starting from 751 structure mismatches:

| step | mismatches |
| --- | --- |
| pixel-position seed, 8.8 gradients | 343 |
| 16.16 gradients, seed from vertex 0 | 343 |
| exact seed per scanline | 125 |
| exact seed at top-left corner, 16.16 steps | 20 |

Anchoring at vertex 0 leaves the error on the wrong side: the reference's 4:3
mapping lands just *below* a texel boundary at exact-integer columns (`u = 79.99`
instead of `80.0`), which only reproduces when the truncated gradient is
accumulated from the left edge. The exact per-scanline seed fixed the horizontal
cases and broke the vertical ones, which is why the origin is the corner rather
than the span start.

s64 rather than s32 for the gradients and the span accumulators: a 16.16 gradient
can reach 2^35 for a thin sliver, and the accumulator adds up to a span's worth of
it. Verified with a scratch harness over six extremal slivers at the documented
edge limits (766 pixels drawn, none outside the compiled texel).

Why not recompute the plane every pixel: correct but several s64 multiplies per
pixel in the hottest loop. Why not keep 8.8 and carry a remainder: two extra
accumulators for less clarity. Colours stay 8.8 and centred: their gradients are
at most a few hundred units, so 8.8 keeps 32-bit intermediates.

Alternative considered: 24.8 or s64 gradient with s32 accumulator. Wider than
needed and slower.

**3. Advance shading unconditionally.**

Move the `r/g/b` step before the `texel == 0` check (or restructure the loop so
the increment happens on every iteration). No new state; the only cost is a
branch reorder.

**4. Verification is a structure diff against the shipped hardware references.**

The reference PNGs are display-transformed (gamma) so an exact colour compare is
meaningless; the suite's existing coverage comparison is the right metric but it
tolerates edge pixels and therefore hides texture-boundary shifts. Verification
compares the drawn/not-drawn mask only. After the change `RenderTexturePolygon*`
sits at 27 structure mismatches (from 751) and the rectangle tests and
`RenderPolygon16BPP` stay at zero. The remaining 27 are confined to the Gouraud
shaded quads: a diagonal band at the shared quad edge plus a few pixels where the
shading ramp crosses the coverage threshold. Both belong to the two open
questions below, not to texture sampling. The comparison is a one-off local
check, not a new test target: `AGENTS.md` keeps hardware validation on the ROMs.

Data layout: unchanged. `SpanParams` keeps plain `s32` fields; u/v merely carry a
different fixed-point scale. All state lives in the stack frame of `raster_draw`
(no arena use, no allocation), consistent with the current rasterizer.

**5. Diagnose the remaining dots with an opt-in GP0 trace plus per-pixel writer
tags.**

The dots that survive the sampling fix carry signatures a texel shift cannot
produce: pure green with R=B=0 exactly over a brown sand polygon, and one-pixel
black lines 10-30 px long. Rather than guess, the GPU gets a trace that answers
"which GP0 packet wrote this pixel" directly:

- every GP0 command that draws or transfers is logged as one line with the field
  index, a monotonic primitive ordinal, the opcode, and its parameter words;
- when the trace is enabled the rasterizer also stores the ordinal into a
  parallel `u16` buffer for each pixel it writes, so a suspicious pixel's ordinal
  maps to one command line.

Alternatives considered. *Visual bisection* (hide lines/rects/polys one at a time)
needs several builds and is ambiguous when categories overlap. *Offline geometry
replay* would re-implement the fill rule in a script and drift from the emulator.
*Framebuffer provenance via a full command ring buffer* costs more per pixel and
still needs a mapping from pixel to command. A `u16` tag is 1 MB and one store per
written pixel while tracing.

The tag write is guarded by a null pointer in `RasterState`, so the default path
pays one predictable branch per pixel. The buffer is allocated from the machine's
persistent arena only when tracing is requested; no allocation happens on the hot
path. Trace output goes to a plain text file and the tag buffer to a raw `u16`
file for one chosen field, so the diagnosis runs headless and needs no window.

**Diagnosis produced by the tool (6.1).** Tracing the intro cinematic at field
6501 (996 Gouraud triangles, one drawing buffer at `(0,0)`) shows every isolated
black dot has tag 0: no command wrote it, so the GP0 clear is still visible. The
pixel above a dot is tagged with a `0x30` Gouraud triangle whose left edge crosses
exactly onto the dot's column: at `y = 73` the edge lands on `x = 428.0`, so the
triangle's floor left bound starts at 428 while the neighbouring polygon's
exclusive right bound (`floor - 1` for an exact right-descending crossing, the
rule validated against `RenderPolygon16BPP`) ends at 426. Column 427 is covered by
neither, so the clear shows through. The same gap explains the residual 27
structure mismatches against `RenderTexturePolygon15BPP`, which sit on the shared
quad diagonal.

The fix is therefore in coverage, not in sampling. Polygon fill now tests each
pixel against the three directed edges with the hardware top-left rule: a pixel
exactly on an edge belongs to the polygon only when that edge is a top or left
edge, so shared edges are covered exactly once. The span-based `floor`/`floor - 1`
bounds are gone with it. Measured effect:

| metric | span bounds | edge functions (chosen) |
| --- | --- | --- |
| holes in the intro cinematic (field 6501) | 9 | 0 |
| holes in the beach attract frame (field 4400) | — | 0 |
| `RenderTexturePolygon15BPP` structure diff | 27 | 280 |
| `RenderPolygon16BPP` structure diff | 0 | 488 |
| rectangle structure diff | 0 | 0 |

The larger reference diffs are all edge pixels, and they are one-sided: the
shipped captures draw the lower-right edge one column inside the geometric edge
(verified row by row on `RenderPolygon16BPP`, for example `y = 14` is `[60..66]`
where the triangle spans `[60, 68)`), while the edge-function fill reaches the
true edge. The coverage suite tolerates them as boundary pixels. `AGENTS.md` puts
visible game output first, so v2 takes the seamless fill.

Testing the pixel centre instead of the position, or dropping only the exact
crossing, each fixed part of the holes and left the rest; only the edge-function
fill with the top-left rule clears the field completely. The pixel-centre variant
still leaves the one-pixel gaps a mesh has where two primitives' shared vertices
do not coincide, so the position test is deliberate.

## Risks / Trade-offs

- **Half-texel shift in already-working content** → Some titles may look slightly
  different after the change. Mitigation: the rectangle path and the 1:1 quad
  tests are unaffected by construction; the hardware references are the arbiter
  for scaled cases; re-check Crash Bandicoot's title, intro, and beach level.
- **Fixing the texcoord `+0.5` also shifts the *first* pixel of every span** →
  Intended, but it changes dither-adjacent colours on stretched textures; the
  dither index depends only on x/y, so no interaction beyond the texel choice.
- **16.16 could overflow for extreme gradients** → A thin, near-degenerate
  triangle can produce a very steep gradient. Mitigation: gradients and span
  accumulators are s64, computed with s64 intermediates before narrowing, and the
  denom-zero rejection is unchanged. Checked against six extremal slivers at the
  documented edge limits.
- **Advancing the ramp on skipped texels changes shades in cut-out Gouraud
  polygons** → Intended (it removes the post-gap colour lag), but it moves a few
  pixels across the coverage threshold in the shaded reference primitives
  (20 → 27 mismatches). Those pixels sit on the quad diagonal band and are part
  of the deferred diagonal question.
- **Reference-based verification is manual** → The structure diff is not part of
  the automated suite. Mitigation: record the before/after numbers in the change
  and rely on the ROM/game check for regressions.
- **The trace can produce very large files** → Mitigation: cap it to one field
  for the tag dump and let the command log be truncated; enable it only for the
  diagnosis run, never by default.
- **The tag write touches the hottest loop** → Guarded by a null pointer and only
  active when tracing; the non-tracing path is one predictable branch.
- **Unresolved hardware assumption: colour sampling point** → Tracked as an open
  question; it does not change the specs or tasks.

## Open Questions

- Does hardware also evaluate Gouraud colours at the pixel position? Deferred:
  no available reference distinguishes it, and the visible difference is below
  one 5-bit quantum.
- What is the hardware rule for a polygon edge that lands exactly on an integer
  when that edge is shared with a neighbouring polygon? Resolved for v2: the pixel
  is kept (see the diagnosis section) because dropping it leaves interior holes
  that the shipped hardware captures do not show in game output. If a primary
  (untransformed) hardware capture later shows the reference notch is real, revisit
  the trade-off; it is a single line in `edge_bound`.
