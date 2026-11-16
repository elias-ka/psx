# Proposal

## Why

psx2 hardcodes NTSC video timing: every field is 263 lines and every scanline
lasts 2152.5 CPU cycles. The GPU's NPB bit (`GP1(08)` bit 3) is mirrored into
GPUSTAT but never affects the clock. A PAL game that programs the documented
vertical range (`Y2` around `0x125`-`0x133`) leaves `gpu_in_vblank` returning
false forever, so VBlank IRQ0 never fires and anything that waits on VSync
stops making progress. PAL content also needs 314-line fields and a ~50 Hz
frame rate, neither of which the current frontend pacing can express.

## What Changes

- Make the GPU scanline clock follow the active video mode: 2152.5 CPU cycles
  per line in NTSC mode and 2167.5 in PAL mode (matched-console assumption).
- Make field length follow the video mode and interlace setting: NTSC uses
  263 lines non-interlaced and 263/262 interlaced; PAL uses 314 and 313/312.
- Keep `GP1(00)` resetting to 256x240 NTSC timing, as the hardware does.
- Accumulate the duration of each completed field in CPU half-cycles so the
  frontend can pace presentation.
- Pace the interactive frontend to the emulated field duration instead of
  letting monitor vsync define the speed. Vsync stays enabled; the frontend
  presents and then sleeps to the field deadline. Headless runs and test
  runners remain unpaced.

Out of scope: a console-region setting, Timer0 dotclock accuracy, GPUSTAT
bit 13/31 refinements, reset phase alignment, PAL auto-centering, and 480i
field weaving.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/gpu`: scanline period, field length, VBlank behavior, reset timing,
  and frontend presentation pacing become video-mode dependent.

## Impact

- `src/v2/gpu.h`, `src/v2/gpu.cpp`: timing constants, mode-aware field clock,
  per-field duration tracking.
- `src/v2/frontend_sdl.h`, `src/v2/frontend_sdl.cpp`, `src/v2/main.cpp`:
  emulated-rate pacing for the interactive loop.
- `openspec/specs/emulator/gpu/spec.md`: delta for PAL/NTSC timing and pacing.
- Hardware reference: `ps1_docs/gpu/timings.md`,
  `ps1_docs/gpu/display-control-commands-gp1.md`,
  `ps1_docs/gpu/status-register.md`.
- No new allocations, no v1 changes. PAL validation needs a PAL PS-EXE, which
  the repository does not currently include.
