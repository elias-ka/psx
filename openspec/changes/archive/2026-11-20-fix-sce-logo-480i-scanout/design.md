# Design

## Context

See `proposal.md` - Why. The display path already separates three concerns:

- `gpu_display_area()` derives the rectangle from `GP1(05)`..`GP1(08)`.
- `gpu_display_row()` / `gpu_display_pixel()` convert rows from that rectangle,
  wrapping at VRAM X=1023 and Y=511.
- `frontend_sdl.cpp` converts the rectangle into a 4:3 base image and presents
  it; `display_output_size()` widens 640x240 to 640x480 but leaves 640x480
  unchanged.

`gpu_display_area()` currently ignores `display_mode` bit 5 (vertical
interlace), so a 480i frame is reported as `Y2 - Y1` lines. The frontend then
stretches that 240-line slice to 480 output lines.

`ps1_docs/gpu/display-control-commands-gp1.md` says interlace must be enabled to
see all lines in 480-line mode and calls the BIOS intro screens an example.
`ps1_docs/gpu/status-register.md` and `ps1_docs/gpu/timings.md` describe the
alternating fields and the `GPUSTAT.31` draw-skip that leaves the other field's
rows in VRAM. DuckStation's equivalent derivation uses
`(Y2 - Y1) << vertical_interlace`, which matches the documentation.

## Goals / Non-Goals

**Goals:**

- Report the correct display rectangle for 480i: doubled line count, same start.
- Scan the whole frame without adding a deinterlacing mode, field-parity state,
  or a second framebuffer.
- Keep 240p output and the existing BIOS boot display unchanged.

**Non-Goals:**

- Changing the rasterizer, texture sampling, palette, or draw-state.
- Fixing the shell's logo phase, its second buffer, or any boot/boot-gating
  behavior.
- Adding a bob/weave/blend deinterlacing option or a field-selection setting.
- Changing window sizing or the 4:3 policy.

## Decisions

### Double the height in the GPU display area

Change `gpu_display_area()` to shift the derived height left by one when
`display_mode` bit 5 is set, then clamp it to the VRAM height. The horizontal
derivation, display start, 24bpp flag, and enable flag stay as they are.

Why here rather than in the frontend: the interlace bit is GPU display state,
and every consumer of the area (window, future screenshots, tests) should see
the same rectangle. Putting the rule in `frontend_sdl.cpp` would duplicate the
register decode and leave `gpu_display_area()` lying to other callers.

Alternative considered: expose an `interlaced` flag on `GpuDisplayArea` and let
the frontend choose a policy. Rejected for this change because the only policy
needed is the hardware one, and a flag invites a configuration surface the
project does not need yet.

### Present the full frame as a VRAM weave

Keep the existing scanout loop and simply read the doubled row count from the
display start. With `GP0(E1h).10=0`, the GPU already skips drawing the field
that is being displayed (`ps1_docs/gpu/misc.md` - Draw to display enable), so
VRAM holds the previous field's rows. Reading all 480 rows is therefore the
weave a CRT performs, and it needs no previous-field copy.

This is also what makes the static SCE logo work: its 480 rows are in VRAM at
once, so the full diamond and `COMPUTER ENTERTAINMENT` become visible as soon as
the rectangle is 480 lines.

Alternative considered: a persistent 640x480 composite buffer updated with the
current field each frame. Rejected: it adds arena state, a copy per field, and a
field-parity source, while producing the same result for this content. It can be
added later if a game exposes a case where VRAM does not already contain both
fields.

Alternative considered: bob deinterlacing (line-double one field). Rejected: it
would show one field's half at a time, causing exactly the half-logo behavior
this change removes.

### No new GPU or frontend state

The doubled height is a pure function of `display_mode` and the vertical range.
No field counter, no frame buffer, and no allocation is added. `GpuDisplayArea`
keeps its current fields.

Timing: the existing requirement that `GP1(07)`/`GP1(08)` writes apply at the
next scanline or field boundary still holds. The height is recomputed whenever
the area is queried, so a mid-frame mode change takes effect on the next
presentation. Exact mid-frame behavior is not a goal.

## Risks / Trade-offs

- **The shell's second buffer may not hold the lower half** -> The archived
  trace once found the bottom buffer receiving a shifted copy of the top half.
  The full-frame check decides this. If the lower half is missing or duplicated,
  record it as a separate shell/boot limitation instead of compensating in the
  GPU.
- **Interlaced content can comb** -> Every field is visible, including rows the
  current field did not redraw. This is the hardware image; a deinterlacing
  option is out of scope and can be added later without changing the rectangle.
- **240p regressions** -> The shift is conditional on the interlace bit. The
  existing 240p BIOS boot scenario and the GPU/PeterLemon manifests must still
  pass.
- **24bpp row math** -> The existing 24bpp conversion already wraps at the row
  edge and uses the same `area.y`; only the row count changes. Cover it with a
  scenario rather than a separate path.
- **Mid-frame changes** -> A mode change during a field may produce one
  transition field with mixed dimensions. The existing boundary rule accepts
  that.

## Migration Plan

No stored data or API migration. Rollback is restoring the unconditional
`Y2 - Y1` height.

## Open Questions

None blocking. Whether the shell draws both halves of the intro is a validation
result, not a design choice.
