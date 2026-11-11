# Tasks

## 1. Build wiring

- [x] 1.1 Link `SDL3::SDL3` on the `psx2` target only, leaving `psx2_base` and the
      test executables untouched. Verify:
      `cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_cpu psx2_test_peterlemon`
      succeeds and `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`
      still passes.
- [x] 1.2 Add `frontend_sdl.h` and `frontend_sdl.cpp` with the opaque `Frontend`
      and its create/pump/present entry points, and add them to the `psx2` target.
      Verify: the build succeeds and `frontend_sdl.h` includes only `base.h`, so
      no `psx2_base` source can see SDL.

## 2. Frontend implementation

- [x] 2.1 Create the SDL window, renderer, and streaming 1024x512 texture with
      nearest scaling, vsync, a resizable window, and a scale clamped to the
      usable display bounds. Verify: the window opens at 1024x512 times the
      requested scale and closes cleanly on quit.
- [x] 2.2 Convert VRAM to opaque `ARGB8888` each frame (expand 5 bits with
      `v << 3 | v >> 2`, ignore bit 15) and present the texture. Verify:
      `psx2 --exe roms/tests/PeterLemon-PSX/CPUTest/CPU/ADD/CPUADD.exe` shows
      the test's PASS pixels in the window.
- [x] 2.3 Keep `tty_poll_bios` on every emulated instruction inside the windowed
      loop and flush stdout once per frame. Verify: both loops poll after every
      `machine_step` and `psx2_test_cpu` still passes; the JaCzekanski images
      need the BIOS boot hook, so `psx2 --exe` cannot reproduce their TTY log.

## 3. CLI and parity

- [x] 3.1 Parse `--headless`, `--scale <n>`, and `--exe <path>`, allow omitting
      the BIOS path when `--exe` is supplied, and document the flags in
      `--help`. Verify: `psx2 --help` lists every flag and each flag runs
      without error.
- [x] 3.2 Confirm `psx2 --headless <bios>` still behaves like the previous CLI:
      runs forever, keeps the per-instruction TTY poll, and never initialises
      SDL. Verify: run for a few seconds and observe no window and no SDL errors.

## 4. Integration

- [x] 4.1 Run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`
      and confirm every test passes, proving the test executables remain
      headless.
- [x] 4.2 Launch the windowed build with a PeterLemon CPU test and confirm the
      PASS screen is visible, the window resizes, and pixels stay
      nearest-neighbour at every scale.
- [x] 4.3 Confirm an SDL initialization failure exits non-zero with the SDL
      error instead of falling back silently. Verify: force an invalid video
      driver and observe the error and exit code.

## Workflow follow-up

- Archive the change with `/opsx-archive` after the tasks above are complete.
