# Design

## Context

See `proposal.md` — Why. Current GPU state relevant to this change:

- `Gpu` holds draw mode, texture window, drawing offset, and raw draw-area
  coordinates, but has no GP1(0x10) info latch and no GPU IRQ state.
- `raster.cpp` clamps primitives with `area_right`/`area_bottom` as exclusive
  upper bounds.
- `fill_rect` masks X with `0x3FF` and uses the width as-is.
- `gp0_finalize` treats `0x1F` as a no-op; `line_word` consumes polyline words
  without drawing.
- `GP1(0x03)` and `GP1(0x08)` update only local fields, not GPUSTAT.
- `interrupts.h` has source 0 (VBlank) and 3 (DMA), but no source 1 (GPU).

Reference emulators (DuckStation `src/core/gpu.cpp`, psxe `psx/dev/gpu.c`)
confirm the command semantics: GP1(0x10) readback, fill X masking to `0x3F0`
and width rounding to 16, inclusive draw-area bounds, and GP0(0x1F) IRQ1.

## Goals / Non-Goals

Goals:

- Make the GPU state the BIOS shell saves through GP1(0x10) round-trip
  correctly, so the shell draws into the buffer it is about to display.
- Match the documented clipping, fill, status, IRQ, and line behavior.
- Keep the software rasterizer and the existing GPU golden-image harness.

Non-Goals:

- 2MB VRAM addressing, 24bpp scanout, exact FIFO/timing, or a backend renderer.
- Preserving the old exclusive draw-area clipping: the one-pixel change is
  intentional and will be verified against the golden images.

## Decisions

### GPUREAD keeps an info latch separate from VRAM readback

Add `u32 info_latch` and `bool info_valid` to `Gpu`. GP1(0x10) computes the
requested value from the current state and stores it. `gpu_read(0)` returns
active VRAM readback data first; otherwise it returns `info_latch`, otherwise
zero. A GP1 soft reset clears the latch. Unsupported subcommands leave the
previous latch intact, matching the documented "returns nothing" behavior.

Subcommands: `0x02` texture window, `0x03` draw area top-left, `0x04` draw area
bottom-right, `0x05` draw offset, `0x07` GPU version, `0x08` zero. Command
decode uses `(command & 0x30) == 0x10`, so `0x10`-`0x1F` mirror the subcommands.

Alternative considered: write the latched value into GP0's VRAM read buffer.
Rejected because an active `0xC0` transfer must keep precedence and the latch is
a separate register, not VRAM data.

### Drawing-area bounds are converted to exclusive raster bounds

`draw_area_right` and `draw_area_bottom` stay as the raw register values. The
rasterizer converts them to exclusive bounds with `+1` and clamps with
saturation at the VRAM width/height. A degenerate area (`left > right` or
`top > bottom`) clips everything.

The fill command remains exempt from the drawing area and offset, as documented.

### Fill alignment is fixed in the fill path

`fill_rect` masks X with `0x3F0`, rounds width up to a multiple of 16, masks Y
and height with `0x1FF`, and draws nothing when the resulting width or height is
zero. This brings the implementation in line with the existing
`VRAM transfer commands move pixels` requirement.

### GP0(0x1F) owns a single GPU IRQ line

Add `bool irq_request` and `bool irq_line` to `Gpu`. GP0(0x1F) sets the request
and GPUSTAT bit 24. A per-step `gpu_update_irq` raises interrupt source 1 on a
0-to-1 transition, following the same edge pattern as the DMA controller.
`GP1(0x02)` clears the request, the line, and GPUSTAT bit 24, and deasserts
I_STAT bit 1. This is a slightly more direct acknowledge than a pure level
model, but it matches the BIOS's use of GP1(0x02) as the acknowledge.

`interrupts.h` gains `INTERRUPTS_IRQ_GPU = 1`.

### GPUSTAT display bits are derived on write

`GP1(0x03)` sets bit 23. `GP1(0x08)` updates bits 16-22 from the mode byte:

```
16 HDS2  mode bit 6
17-18 HDS mode bits 0-1
19 VDS  mode bit 2
20 NPB  mode bit 3
21 LBS  mode bit 4
22 IRS  mode bit 5
```

Bits 14/15 (v1 reverse, TBY2) stay out of scope; the status word keeps them at
their reset values. The update masks only these bits so DMA, ready, RFFL, and
field bits survive.

### GP1(0x09) is latched but VRAM stays 1MB

The command is accepted and the enable bit stored, but the fixed 1MB VRAM model
is unchanged. This keeps the command from being silently ignored while avoiding
a 2MB addressing change that no current game/test needs.

### Lines use a dedicated Bresenham path in the rasterizer

Add `raster_draw_line` taking endpoint positions and colors. It applies the
drawing offset and inclusive clip, walks the major axis, interpolates Gouraud
colors, and handles the documented 1x1 case for overlapping endpoints. The GPU
line decoder keeps the first vertex and draws a segment when the next vertex
arrives; the first vertex is the command color for flat lines or the first
color word for Gouraud. `0x50005000` ends the stream at a vertex boundary.

Textured lines do not exist in the line family, so no texture path is added.
Dithering for lines can reuse the existing dither helper once the line path
exists; if that is not wired in the first pass, it is recorded as a known gap.

Alternative considered: reuse the polygon rasterizer with a thin quad.
Rejected because line endpoints are inclusive and the polygon fill rule excludes
the lower-right edge, which would leave gaps at joins.

## Risks / Trade-offs

- **Inclusive clipping shifts golden images by one pixel** → rerun the GPU
  manifest early; only change references if the mismatch is exactly the
  previously clipped edge.
- **GP1(0x10) latch collides with VRAM readback** → keep `read_active`
  precedence and add a probe that performs both in sequence.
- **GPU IRQ acknowledge clears the I_STAT latch** → match the BIOS's use of
  GP1(0x02); if a test expects the latch to survive, revisit with a line-state
  model instead of clearing the bit.
- **Lines have no golden test** → validate with a sideloaded PS-EXE line
  scene; add a line asset later if the GPU manifest grows.
- **GP1(0x09) no-op** → document the 1MB limitation; revisit only if a 2MB-VRAM
  title is targeted.

## Observed Results

Verified with temporary PS-EXEs and VRAM/status probes:

- `GP1(0x10)` subcommand 3 after setting the draw area to `(5,6)` returns
  `0x1805` through GPUREAD.
- GP0 `0x1F`: GPUSTAT `0x15802000` (bit 24) and `I_STAT` `0x00000002`; after
  `GP1(0x02)`: GPUSTAT `0x14802000` and `I_STAT` `0x00000000`.
- Inclusive clip: a 4x4 rectangle clipped to `(0,0)-(1,1)` writes `(1,1)` and
  not `(2,1)`.
- Fill alignment: an unaligned `x=5,w=1` fill writes `(0,0)` and `(15,0)` but
  not `(16,0)`.
- Lines: a flat line, a Gouraud line with red/blue endpoints, and a polyline
  all write the expected pixels.
- GPUSTAT after `GP1(03)` disable and `GP1(08)` mode `0x3F`: `0x94FE2000`, with
  mode bits `0x7E0000` and DMSK set.

Validation uses sideloaded PS-EXEs rather than a BIOS boot, matching the
project direction. The SONY logo still alternates between a drawn buffer
(`sy=1`, mean 157) and a black buffer (`sy=241`, mean 8): the shell draws only
buffer A while its VBlank callback flips the display start, and its `GP1(0x10)`
save routine at `0x80050440` is not reached during the boot logo. That flip is
shell phase behavior, outside GPU command state and outside this change.

## Migration Plan

No data migration. The GPU remains a pure function of its register state; the
change is observable through the same MMIO and display paths. Roll back by
restoring the exclusive clip, the old fill path, and the no-op GP1 handlers.

## Open Questions

- Whether the GPU version returned by GP1(0x10, 0x07) should be 1 or 2 for the
  SCPH1001 GPU profile. The BIOS does not currently branch on it; default to 2
  and revisit if a game checks it.
