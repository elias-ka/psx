# Proposal

## Why

The GPU is missing documented command state that software commonly saves and
restores. In particular, the BIOS shell saves the draw area/offset through
`GP1(0x10)`; we ignore it, so the saved state at `0x800DE9A0` is all zeros.
Cross-checking against DuckStation and psxe also found inclusive draw-area
bounds, GP0 `0x02` fill alignment, GP0 `0x1F` IRQ1, status mirroring, and
polyline rendering missing or incomplete.

The SONY-logo phase also flashes between a drawn front buffer and an empty back
buffer. That was investigated and traced to the shell's draw-target/VBlank
phase, not GPU command state, so it is not addressed here. Validation for this
change uses sideloaded PS-EXEs rather than a BIOS boot.

## What Changes

- Implement `GP1(0x10)` GPU-info readback (`0x02` texture window, `0x03` draw
  area top-left, `0x04` draw area bottom-right, `0x05` draw offset, `0x07`
  version, `0x08` unknown) through a GPUREAD latch.
- Treat the drawing area's right and bottom as **inclusive**, matching hardware
  and the reference emulators.
- Fix GP0 `0x02` fill alignment: mask X to 16 pixels and round width up to a
  multiple of 16. The current spec already requires alignment; the
  implementation does not do it.
- Implement GP0 `0x1F` interrupt request (`GPUSTAT` bit 24 plus GPU IRQ1), with
  `GP1(0x02)` acknowledging it.
- Mirror `GP1(0x03)`/`GP1(0x08)` into GPUSTAT display bits 17-23, and latch
  `GP1(0x09)` upper-VRAM addressing.
- Render GP0 `0x40`-`0x5F` polylines (flat and Gouraud) instead of consuming
  them without drawing.

Explicitly out of scope: 24bpp display, exact GPU FIFO/timing, 2MB VRAM
addressing, and OpenGL/backend rendering.

## Capabilities

### New Capabilities

<!-- None. -->

### Modified Capabilities

- `emulator/gpu`: adds GPU-info readback, inclusive drawing-area clipping,
  GP0(1F) interrupt behavior, display-status mirroring, GP1(09), and polyline
  rendering. The existing fill-alignment requirement is unchanged; the
  implementation is brought into line with it.

## Impact

- `src/v2/gpu.cpp`, `src/v2/gpu.h`: GP1 dispatch, GPUREAD latch, status bits,
  fill alignment, line stream.
- `src/v2/raster.cpp`, `src/v2/raster.h`: inclusive draw-area bounds and line
  rasterization.
- `src/v2/interrupts.h`/`interrupts.cpp`: GPU IRQ source 1 and acknowledge.
- `src/v2/gpu_test_runner.cpp`: only if the inclusive-edge change exposes a
  reference-image expectation that needs review.
- References: `ps1_docs/gpu/display-control-commands-gp1.md` for GP1(0x10) and
  GP1(09), `ps1_docs/gpu/rendering-attributes.md` for draw-area bounds,
  `ps1_docs/gpu/render-line-commands.md` for polylines,
  `ps1_docs/gpu/status-register.md` for GPUSTAT/IRQ bits.
