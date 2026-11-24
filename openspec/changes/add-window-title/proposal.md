# Proposal

## Why

The window is always titled `psx2`, so with several builds, discs, or sideloaded
PS-EXEs open it is impossible to tell which one is running. The disc or
executable already carries a usable name; surface it in the window title.

## What Changes

- Record a display title when a disc or executable is loaded:
  - a CUE `TITLE` directive before the first `TRACK`, or
  - a real ISO9660 primary-volume identifier, or
  - the disc image file stem when the volume identifier is a serial such as
    `SCUS-94900`, or
  - the host PS-EXE file stem for `--exe` runs.
- Pass the title to `frontend_create` and set the window title to
  `psx2 | <title>`. With no title, keep `psx2`.
- The title is set once at load; it does not change when the game changes video
  mode or resets.
- **Out of scope**: track titles, memory-card titles, runtime disc mounting, and
  any attempt to derive a title from the PS-X EXE header (it has a region
  marker, not a game title; see
  `ps1_docs/cdr/cdromfileformats/executables.md`).

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- `platform/display`: add a requirement that the window title identifies the
  running game when a title is available.

## Impact

- `src/v2/disc.h`, `disc.cpp`: disc title storage, CUE `TITLE`, ISO volume ID.
- `src/v2/main.cpp`: title selection and the `Sideload` title.
- `src/v2/frontend_sdl.h`, `frontend_sdl.cpp`: `frontend_create` takes a title
  and builds the window title.
- `src/v2/test_base.cpp`: disc title parsing test.
