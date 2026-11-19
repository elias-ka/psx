# Proposal

## Why

The window stretches the emulated picture to whatever size the window happens to
be. At the default `--scale 2` the window is 640x480 and the result is a clean
2x, but resizing or maximizing sends `SDL_RenderTexture` a null destination and
the whole image is resampled to an arbitrary factor: on the 2560x1440 desktop
here a maximized window turns a 320x240 picture into 8x across and 5.8x down, so
columns alternate between eight and seven pixels and rows between six and five.
Nearest sampling keeps it sharp but not even, which reads as shimmer while the
screen scrolls.

The frontend also force-resizes the window whenever the emulated display mode
changes, so a window the user has positioned and sized is silently taken back
over.

## What Changes

- Present the picture at whole-number multiples of the emulated image and
  letterbox the remainder, using SDL's `SDL_LOGICAL_PRESENTATION_INTEGER_SCALE`
  instead of filling the window with a stretched copy.
- Keep the existing 4:3 aspect correction as the base image that gets scaled.
- Open the window at the largest whole multiple that fits the usable desktop by
  default (`--scale 0`), with explicit `--scale 1..8` still honoured.
- Stop resizing the window when the emulated display mode changes; update the
  logical size and let the letterbox absorb the difference.
- Guard against a window too small for an integer factor by setting a minimum
  window size.

Out of scope: a raw/square-pixel aspect mode, fullscreen, shaders, and
high-DPI pixel-density handling (the reference machine runs at 100% scaling;
the design records the trade-off).

## Capabilities

### New Capabilities

- `platform/display`: how the host presents the emulated picture — whole-number
  scaling, aspect base, letterboxing, and window sizing behaviour.

### Modified Capabilities

- None. No other capability describes the window.

## Impact

- `src/v2/frontend_sdl.{h,cpp}`: logical presentation, auto-fit, minimum size,
  removal of the mode-change window resize.
- `src/v2/main.cpp`: `--scale 0` default and help text; `parse_scale` range.
- No core changes; the GPU still produces the same display area and the capture
  harness is unaffected.

Verification is visual plus a small amount of arithmetic: the presented factor
must be a whole number at any window size, the aspect must stay 4:3, and the
initial window must be the largest multiple that fits. `ps1_docs/gpu/` has no
bearing here — this is host presentation, not emulated hardware.
