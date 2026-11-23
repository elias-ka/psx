# Design

## Context

Sampling lives in `sample_texel` in `src/v2/raster.cpp`. It receives the texture
coordinate already truncated to texels, wraps it into the 0..255 page window,
applies the texture window, and resolves 4-bit, 8-bit or 15-bit texels through the
primitive's CLUT. `write_span_textured` calls it once per pixel and skips the pixel
when the result is zero.

The span keeps texture coordinates in 16.16 (`SpanParams::u`/`v`), so the
fractional part needed for filtering is already present: the low 16 bits are the
weight between the current texel and the next one.

`RasterState` is rebuilt per primitive from the GPU, so a filter mode there is a
single extra field, and `make_raster_state` can copy it from a new `Gpu` field.

## Goals / Non-Goals

**Goals:**

- Bilinear sampling for all three texture depths, resolved through the CLUT.
- Zero cost and identical output when the mode is `nearest`.
- The setting independent of emulated GPU state, so a game reset cannot clear it.
- No change to the golden-image suite or reference comparisons.

**Non-Goals:**

- Perspective correction, mipmapping or anisotropic filtering.
- Framebuffer or sprite post-processing; the frontend's whole-number scale is left
  alone.
- Filtering dither or semi-transparency maths.
- Any timing or accuracy goal; this is presentation only.

## Decisions

**1. Filter the sampled texel, not the framebuffer.**

Blending four texels at the sampling point smooths texel edges inside a polygon,
which is what reads as "pixelated", and it also averages away single-texel
outliers such as a stray palette entry. A post-process pass over the finished frame
would blur polygon edges and text as well, and it would need the whole 15-bit frame
plus a second buffer, so it is rejected.

**2. Take the weights from the existing 16.16 coordinate.**

`write_span_textured` already holds `u`/`v` in 16.16. The integer part is the texel
and the low 16 bits are the fraction, so bilinear needs no new state and no extra
division per pixel: shift the fraction down to 8 bits and blend. Truncating the
fraction to 8 bits matches the precision of the texture coordinate itself.

**3. Transparency follows the top-left texel.**

If the texel containing the sample point is zero, the pixel is skipped, exactly as
in nearest sampling. Blending in a transparent neighbour would either make a hole
opaque or bleed colour past a cut-out edge. This mirrors the rule hardware uses for
the unfiltered path and keeps sprite silhouettes clean.

**4. Blend in 8-bit channels after expansion, saturate, then quantise.**

Each of the four texels goes through the same CLUT and page lookup as nearest
sampling, is expanded to 8-bit channels, and the weighted sum is divided by 256 so
the result stays inside the channel range. Modulation, dithering, semi-transparency
and the mask bit then run unchanged on the filtered colour, so all of the existing
behaviour keeps working with one code path.

**5. The mode lives on the GPU, defaults to nearest, and the app turns it on.**

`Gpu` gains a filter field that `gpu_clear_state` preserves (like the trace
fields), `make_raster_state` copies it into `RasterState`, and `main.cpp` sets it
from `--filter` with `bilinear` as the app default. The test harness constructs its
own machine and never sets the field, so the golden-image suite stays
nearest-sampled and pixel-exact.

## Risks / Trade-offs

- **Softer image than hardware** → Intended; `--filter nearest` restores exact
  output, and the test paths stay on nearest.
- **Texel bleed at texture-atlas edges** → Bilinear averages texels that belong to
  a neighbouring image in the same page, which can show as a faint seam at atlas
  borders. Standard trade-off for this feature; the top-left transparency rule
  keeps cut-outs clean, and the setting is opt-out.
- **Four samples per pixel under filtering** → Only when enabled; the nearest path
  keeps its single fetch and branch layout.
- **Wrapping at the 256-texel page edge** → The two extra texel fetches use the same
  masked-coordinate path, so they wrap inside the page instead of reading the next
  page.

## Migration Plan

None: the change adds a runtime option. Nearest remains the default for every
non-app caller.
