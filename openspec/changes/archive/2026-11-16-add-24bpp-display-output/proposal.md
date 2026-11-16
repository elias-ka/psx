# Proposal

## Why

psx2 currently presents a black image for a 24bpp display and prints a one-time
"24bpp display output is not implemented" notice. The GPU's display helper
returns black whenever the mode bit is set, and the golden-image harness reads
every pixel as 15bpp regardless of the active mode. The PeterLemon
`MemoryTransfer24BPP` test and its 320x224 reference are already present but
excluded from the manifest, and they fail today with 1830 mismatched pixels.

24bpp is the display format used by MDEC video and a few 2D games. Draw commands
always write 15bpp (`ps1_docs/gpu/display-control-commands-gp1.md:190`), so the
missing piece is scanout: reading the three-byte pixel stream that direct VRAM
transfers produce.

## What Changes

- Add 24bpp scanout to `gpu_display_pixel`: three consecutive VRAM bytes per
  pixel in R/G/B order, two pixels per three halfwords, starting at the display
  start halfword and wrapping at the VRAM row edge.
- Remove the frontend's 24bpp black fallback and one-time warning.
- Make the GPU test harness derive the displayed image with the active color
  depth instead of always reading 15bpp.
- Add `MemoryTransfer24BPP` to `roms/tests/gpu_tests.txt` as an exact golden
  test. Its reference contains only black, white, and red, so exact comparison
  is valid.
- Add spec deltas for `emulator/gpu` and `testing/gpu-harness`.

Out of scope: 24bpp draw commands (the hardware cannot output them), MDEC
decode, 24bpp `GP0(C0)` readback, 2MB VRAM, 480i field weaving, exact 24bpp
display timing cost, and odd display-start alignment quirks.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/gpu`: 24bpp display scanout becomes a supported color depth.
- `testing/gpu-harness`: the derived display image follows the active color
  depth, enabling 24bpp golden tests.

## Impact

- `src/v2/gpu.h`, `src/v2/gpu.cpp`: 24bpp scanout and header documentation.
- `src/v2/frontend_sdl.h`, `src/v2/frontend_sdl.cpp`: remove the 24bpp warning
  and unused state.
- `src/v2/gpu_test_runner.cpp`: mode-aware derived image.
- `roms/tests/gpu_tests.txt`: add the 24BPP golden test.
- `openspec/specs/emulator/gpu/spec.md` and
  `openspec/specs/testing/gpu-harness/spec.md`: delta specs.
- Hardware reference: `ps1_docs/gpu/video-memory-vram.md`,
  `ps1_docs/gpu/display-control-commands-gp1.md`,
  `ps1_docs/gpu/status-register.md`.
- No new allocations, no v1 changes, no MDEC dependency.
