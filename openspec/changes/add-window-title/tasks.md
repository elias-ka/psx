# Tasks

## 1. Disc title

- [x] 1.1 Add `DISC_TITLE_SIZE`, title storage and `disc_title()` to `Disc`,
  trim/copy the title in `disc_set_title`, and clear it in `disc_clear`.
  Verify: `psx2_test` builds; the disc tests still pass.
- [x] 1.2 Parse a CUE `TITLE` before the first `TRACK`, and after a CUE parse
  or a direct `.iso`/`.bin` load read the ISO9660 primary-volume identifier
  when no CUE title was set. Verify: `psx2_test` includes a CUE `TITLE` case
  and an ISO volume-title case, and both pass.
- [x] 1.3 Add the CUE/ISO title checks to the disc test fixture. Verify:
  `psx2_test` passes and the tests fail if the title buffer is empty or the
  wrong field is read.

## 2. Window title

- [x] 2.1 Add `path_stem(Str)` to `runner.h`/`runner.cpp`, use it for a host
  `--exe` title, and add `title` to `Sideload`. Verify: a foundation test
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
