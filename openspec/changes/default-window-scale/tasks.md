# Tasks

## 1. Default scale

- [x] 1.1 Change the `Options::scale` default from 1 to 2 in `src/platform/options.h`, and update the `--scale` help text in `src/platform/options.cpp` and the default in `docs/launcher.md`.
- [x] 1.2 Verify a fresh start (no `psx.ini`, no `--scale`) opens at 640x480, that an explicit `--scale 1` still opens at 320x240, and that a remembered `scale = 1` in `psx.ini` is honoured.

## Workflow follow-up

- Archive the change once the user has reviewed it.
