# Tasks

## 1. Disc title

- [x] 1.1 Add `DISC_TITLE_SIZE`, title storage and `disc_title()` to `Disc`,
  trim/copy the title in `disc_set_title`, and clear it in `disc_clear`.
  Verify: `psx2_test` builds; the disc tests still pass.
- [x] 1.2 Parse a CUE `TITLE` before the first `TRACK`, and after a CUE parse
  or a direct `.iso`/`.bin` load read the ISO9660 primary-volume identifier.
  A serial-shaped volume ID (`SCUS-94900`) loses to the image file stem, which
  is used verbatim. Verify: `psx2_test` includes a CUE `TITLE` case, an ISO
  volume-title case, and a serial-vs-file-stem case, and all pass.
- [x] 1.3 Add the CUE/ISO/serial title checks to the disc test fixture. Verify:
  `psx2_test` passes and the serial case keeps `Crash Bandicoot (USA)` intact.

## 2. Window title

- [x] 2.1 Add `path_stem(Str)` to `base.h`, use it for the disc image and a
  host `--exe` title, and add `title` to `Sideload`. Verify: a foundation test
  covers simple, dotted, and directory-qualified paths.
- [x] 2.2 Change `frontend_create` to take a `Str title`, build
  `psx2 | <title>` in the arena (or `psx2` when empty), and pass it to
  `SDL_CreateWindowAndRenderer`. Verify: `psx2` builds, `psx2 --help` works,
  and a windowed run with a titled disc or `--exe` shows the expected title.

## 3. Integration

- [x] 3.1 Run `ctest --test-dir out/build/x64-windows -R psx2
  --output-on-failure`. Verify: every suite passes.
- [x] 3.2 Run `openspec validate add-window-title --strict`. Verify: the
  change validates with no errors.

## Workflow follow-up

- Archive the change after the window title is observed in a windowed run.
