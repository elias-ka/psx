# Design

## Context

See `proposal.md` - Why for the visible-VRAM problem this change addresses.

The GPU already stores `display_start_x`, `display_start_y`, `display_h_start`,
`display_h_end`, `display_v_start`, `display_v_end`, `display_mode`, and
`display_enabled`. The scanline/VBlank clock uses the vertical range for IRQ0,
but no code converts the display registers into a visible rectangle.

The SDL frontend owns a 1024x512 RGBA buffer and a streaming texture. It
converts every VRAM pixel and stretches the full texture into the window.

The GPU test harness has a separate `derive_image` path that uses
`display_start_x/y` and the reference PNG dimensions. That path stays as it is
so golden-image references continue to determine their own comparison size.

## Goals / Non-Goals

**Goals:**

- Expose the active display rectangle from the GPU state.
- Present only that rectangle in the SDL frontend at VBlank.
- Derive a 4:3 window from the source rectangle and scale it sensibly.
- Show black when the display is disabled.

**Non-Goals:**

- 24bpp display output.
- Exact 480i field weaving/deinterlacing.
- PAL timing, scanline filters, and shaders.
- Changing the GPU test harness comparison geometry.
- Changing GPU readback or drawing behavior.

## Decisions

### The GPU exposes a display-area helper

Add a small plain struct and free functions in `gpu.h`:

```text
struct GpuDisplayArea {
    u32 x;
    u32 y;
    u32 width;
    u32 height;
    bool enabled;
    bool bpp24;
};

GpuDisplayArea gpu_display_area(Gpu const* gpu);
```

`x`/`y` come from `GP1(05)`. `width` uses the `GP1(06)` range and the
`GP1(08)` resolution:

```text
cpp = HDS2 ? 7 : (256->10, 320->8, 512->5, 640->4)
width = (((X2 - X1) / cpp) + 2) & ~3
```

If the range is unusable (zero or inverted), fall back to the mode width
(256, 320, 512, 640, or 368). `height = Y2 - Y1`, masked to the documented
range. `enabled` comes from `GP1(03)`, and `bpp24` from `GP1(08)` bit 4.

Keeping this in the GPU means the frontend does not duplicate register
decoding and future consumers (for example a screenshot or test harness) can
share it.

### The frontend converts only the display rectangle

`frontend_create` takes `Gpu const*` instead of a raw VRAM pointer. The
frontend keeps its existing 1024x512 RGBA allocation, but `frontend_present`
walks the display area:

```text
for y in 0..height:
    sy = (display.y + y) & 511
    for x in 0..width:
        sx = (display.x + x) & 1023
        vram[sy * 1024 + sx] -> RGBA at buffer[y * width + x]
```

The RGBA result is contiguous, so horizontally wrapping displays and displays
starting near the right/bottom edge update a clean texture region. The texture
is updated at `(0, 0, width, height)` and rendered with the same source rect.

If the display is disabled, the frontend fills the output region with black
instead of sampling VRAM. 24bpp mode is not converted in this change; a display
in 24bpp mode should be recorded as unsupported rather than silently reading
15bpp pixels.

### The output is 4:3

The source is intended for a 4:3 television. Compute:

```text
output_width  = max(display_width, display_height * 4 / 3)
output_height = output_width * 3 / 4
```

Examples:

```text
640x239 -> 640x480
320x240 -> 320x240
256x240 -> 320x240
512x240 -> 512x384
```

`--scale` multiplies the output dimensions. The existing desktop-fit check
caps the scale so the window remains usable. If the display area changes
between frames, call `SDL_SetWindowSize` when the computed output size differs.

Alternative considered: square-pixel native aspect (`640x239`). It is simpler
and sharper for high-resolution modes but is visibly wider than a TV picture.
The 4:3 rule matches the console's intended output and is the default.

### Timing boundary is unchanged

The frontend already presents when `gpu.field_ready` is set at VBlank. This
change only changes what is sampled and how the window is sized. No new frame
clock or interrupt behavior is introduced.

### 24bpp and 480i are explicit gaps

The active rectangle can describe a 24bpp or 480-line mode, but this change
only converts 15bpp pixels and does not weave 480i fields. The GPU helper
reports `bpp24` so the frontend can show a clear fallback and a later change can
fill it in without changing the display-area API.

## Risks / Trade-offs

- **4:3 output is a presentation choice** -> It matches a television but is not
  pixel-perfect for users who prefer square-pixel native aspect. The viewport
  rule is centralized in `main.cpp`/`frontend_sdl.cpp` so it can be changed
  without touching GPU state.
- **Horizontal range edge cases** -> Unusual `X1`/`X2` values fall back to the
  mode width. Overscan and mis-centered displays may be slightly cropped until
  the range math is refined.
- **480i/24bpp remains unsupported** -> A 480i or 24bpp display may look
  incomplete or fall back to black. The display-area helper still reports the
  mode so the limitation is visible.
- **Window resizing** -> `SDL_SetWindowSize` on a mode change can briefly
  flicker or move the window. The frontend only resizes when the computed
  dimensions change.
- **Display state changes mid-frame** -> The frontend samples at VBlank, so a
  register change can take effect one field later. This matches the existing
  VBlank presentation boundary.
- **Test harness geometry** -> The golden-image harness keeps its reference
  dimensions; it does not consume `gpu_display_area` in this change.

## Observed Results

Verified with the headless BIOS sample and a windowed screenshot:

- BIOS display registers: start `(0, 241)`, `X1=608`, `X2=3168`, `Y1=16`,
  `Y2=255`, mode 3 (640 pixels, 15bpp, non-interlaced), display enabled.
- `gpu_display_area` reports 640x239 at `(0, 241)`, enabled, 15bpp, and the
  4:3 output rule gives 640x480.
- At `--scale 1` the window client area was 640x480 and the SONY boot logo
  filled it, so the frontend crops to the active rectangle instead of showing
  the full 1024x512 VRAM.
- 320-pixel mode with `X1=600`/`X2=3160` derives a width of 320.

Deviations recorded from the plan:

- The helper clamps width and height to 1024x512 so the existing RGBA
  allocation stays bounded when a display register value is larger than VRAM.
- An unusable vertical range (`Y2 <= Y1`) falls back to the mode height (240,
  or 480 when VDS is set), mirroring the horizontal fallback.
- A 24bpp display presents black and prints a one-time unsupported notice
  instead of sampling 15bpp pixels.
- 480i and 24bpp were not exercised by the BIOS boot.

Follow-up observed while validating: the shell double-buffers by alternating
`GP1(05)` between VRAM rows 1 and 241 every field, and presents the active
rectangle at VBlank. During the boot logo fade the two buffers can differ, so
the displayed background flashes between the fade frame and a stale buffer.
The frame pacing and rectangle derivation are correct; the difference comes
from the GPU draw-offset interaction with the shell's full-screen background
quads and belongs to a separate GPU drawing fix.

## Migration Plan

No external data or saved state changes. The change is internal to the GPU
display helpers and the SDL frontend. Rollback is a revert of the helper, the
frontend API change, and the GPU spec delta.

## Open Questions

- Whether the default 4:3 output should be configurable (native pixels, integer
  scaling, or an aspect override) can be added later without changing the
  display-area derivation.
- 24bpp conversion and 480i field weaving are separate follow-ups.
