# Proposal

## Why

A fresh launch opens at one times the 320x240 base image. That was chosen when
the shell was added, but on a modern desktop a 320x240 window is too small to
read the launcher or the game, and every new user has to resize it or touch the
scale setting before the application is usable.

## What Changes

- The default window scale becomes two: a fresh start opens at 640x480.
- An explicit scale still wins: `--scale`, `psx.ini`, and the Settings menu are
  unchanged, so one times remains available for small displays.
- A default that does not fit the desktop is still reduced to the largest whole
  multiple.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `platform/display`: the default window scale changes from one to two, in both
  the opening-size requirement and the pre-boot sizing requirement.

## Impact

- `src/platform/options.h`: the `scale` default.
- `src/platform/options.cpp` and `docs/launcher.md`: the documented default.
