# Proposal

## Why

The SDL frontend currently converts the entire 1024x512 VRAM and stretches it
into the window. The BIOS has its display enabled as a 640x239 image starting
at VRAM `(0, 241)`, so the visible console picture appears as a small region
inside a much larger raw-VRAM view.

The GPU already stores the display start point, horizontal range, vertical
range, display mode, and enable bit. This change turns that state into an
active display rectangle and presents only that rectangle.

## What Changes

- Add a GPU display-area description derived from:
  - `GP1(05)` display start in VRAM.
  - `GP1(06)`/`GP1(08)` horizontal range and resolution to derive the visible
    width.
  - `GP1(07)` vertical range to derive the visible height.
  - `GP1(03)` display enable.
- Expose 15bpp display pixels as RGB555-derived colors and wrap the source at
  the VRAM edges.
- Report a black image while the display is disabled.
- Update the frontend to:
  - Convert only the active display rectangle into a contiguous RGBA image.
  - Present at the existing VBlank boundary.
  - Resize the window when the display mode changes.
  - Use a 4:3 output by default:
    `output_width = max(source_width, source_height * 4 / 3)` and
    `output_height = output_width * 3 / 4`.
- Keep `--scale` as the integer output multiplier and continue fitting the
  window to the usable desktop.

Explicitly out of scope:

- 24bpp display output.
- Exact 480i deinterlacing and field weaving; a 480-line display is shown as
  the active rectangle.
- PAL timing, letterboxing, scanline filters, and shaders.
- GPU readback, GPU FIFO timing, and drawing changes.
- CD-ROM, SIO0, SPU, MDEC, and GTE work.

## Capabilities

### New Capabilities

<!-- None. The GPU owns display-area selection and 15bpp display semantics;
     the SDL presentation is an implementation detail. -->

### Modified Capabilities

- `emulator/gpu`: adds active display-area derivation, 15bpp display mapping,
  display-off black output, and VRAM-edge wrapping for display scanout.

## Impact

- `src/v2/gpu.h`, `src/v2/gpu.cpp`: display-area helpers and 15bpp display
  pixel mapping.
- `src/v2/frontend_sdl.h`, `src/v2/frontend_sdl.cpp`: display-area RGBA
  conversion, 4:3 output sizing, and window resizing.
- `src/v2/main.cpp`: pass the GPU display state to the frontend.
- `openspec/specs/emulator/gpu/spec.md`: delta with the new display
  requirements.
- Validation uses the windowed BIOS boot screen, the headless display-state
  sampler, and the existing GPU golden-image suite. A windowed run remains a
  manual visual check.

Hardware references: `ps1_docs/gpu/display-control-commands-gp1.md`,
`ps1_docs/gpu/video-memory-vram.md`, and
`ps1_docs/gpu/status-register.md`.
