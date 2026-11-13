# Proposal

## Why

The v2 window freezes on most PeterLemon demos and any software that sets a
vertical display range with `Y2` past the field length. The frontend presents
only when the GPU enters VBlank, but `Y2=264` on a 263-line NTSC field
deliberately suppresses VBlank IRQ0, so the frame-ready flag is never set and
the present loop spins forever. Headless runs finish and VRAM matches the
reference PNGs; only presentation hangs.

## What Changes

- Add a field-boundary frame tick to the GPU, set when the scanline wraps from
  the last line of a field to line 0, independent of VBlank and IRQ0.
- Make the windowed frontend and `machine_run_frame` wait on that tick, clear
  it, and present one frame per boundary.
- Keep VBlank IRQ0 and the documented out-of-range `Y2` suppression unchanged.
- Add a GPU requirement that presentation follows field boundaries, with
  scenarios for out-of-range `Y2` and equal `Y1`/`Y2`.

Explicitly out of scope: exact presentation timing, host VSync behavior, frame
pacing accuracy, 24bpp output, TV overscan cropping, and any change to IRQ0
generation.

## Capabilities

### New Capabilities

<!-- None. -->

### Modified Capabilities

- `emulator/gpu`: adds a field-boundary frame tick and requires presentation to
  follow it instead of VBlank IRQ0.

## Impact

- `src/v2/gpu.h`, `src/v2/gpu.cpp`: frame tick state, set on field wrap and
  cleared on reset.
- `src/v2/main.cpp`: windowed loop waits on the frame tick instead of
  `field_ready`.
- `src/v2/machine.cpp`: `machine_run_frame` uses the same tick.
- No new dependencies or heap allocation.

References: `ps1_docs/gpu/display-control-commands-gp1.md` (GP1(07h) and the
out-of-range `Y2` note), `ps1_docs/gpu/timings.md` (field lengths), and
`openspec/specs/emulator/gpu/spec.md`.
