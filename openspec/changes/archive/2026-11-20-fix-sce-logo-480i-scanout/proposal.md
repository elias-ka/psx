# Proposal

## Why

The SCE boot splash is still rendered as a vertically stretched top half. With
`SCPH1001.BIN` the SONY wordmark appears about twice as tall as the reference,
the orange diamond is cut off at its widest line, and `COMPUTER ENTERTAINMENT`
is absent.

The geometry and colors are already correct in VRAM. The display path drops the
interlace doubling: `gpu_display_area` always reports `Y2 - Y1` lines, so the
BIOS's 480-line interlaced logo is presented as one 240-line slice, then the
frontend widens that slice to 4:3. The full 480-line frame is already in VRAM;
it is never scanned out.

`ps1_docs/gpu/display-control-commands-gp1.md` states that interlace must be
enabled to see all lines in 480-line mode and names the BIOS intro screens as an
example. `ps1_docs/gpu/status-register.md` and `ps1_docs/gpu/timings.md`
describe the alternating fields that make up the frame.

## What Changes

- Derive the display height with the interlace vertical doubling: a display
  range of `Y2 - Y1` lines is 240 lines in 240p and 480 lines in 480i.
- Scan the full doubled rectangle from the display start, wrapping at VRAM
  Y=511, so the frontend presents the two fields as one 480-line image. This is
  a weave of the fields: the GPU's interlace draw-skip leaves the previous
  field's rows in VRAM.
- Keep 240p output unchanged, including the BIOS boot display that the existing
  spec pins at 640x239.
- Add spec coverage for interlaced scanout and a test for the doubling, and
  verify the SCE splash against the reference frame.
- **Out of scope**: rasterizer, texture, or palette changes; boot/shell timing,
  CD/mechapon, kernel scheduling, HLE BIOS; a deinterlacing-mode option or
  field-selection UI; changing 240p output or window sizing.

## Capabilities

### New Capabilities

<!-- None. -->

### Modified Capabilities

- `emulator/gpu`: the active display rectangle and scanout must honor
  `GP1(0x08)` vertical interlace by reading the full doubled line count, while
  240p behavior stays unchanged.

## Impact

- `src/v2/gpu.cpp` and `src/v2/gpu.h`: display area derivation and scanout.
- `src/v2/frontend_sdl.cpp`: no logic change expected; it already presents the
  rectangle and applies the 4:3 rule. A 640x480 area resolves to a 640x480 base
  image, so the window does not resize.
- `openspec/specs/emulator/gpu/spec.md`: new interlaced scanout requirement.
- Validation: SCE splash visual check against the reference frame, `psx2_test`,
  the GPU manifest, and the PeterLemon CPU manifest.
