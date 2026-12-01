# Proposal

## Why

`psx_sdl` can only start a session from a complete command line: BIOS, disc or
PS-EXE, region, cards, and display options are all argv. Without a path it
refuses to start at all. Running a game therefore requires remembering flag
spellings, and every choice is forgotten between runs.

A first-time user with a BIOS image and a `.cue` has no obvious way in. The
windowed application should be able to start with no arguments, show what it
knows, let the user pick media, and remember the choices for next time.

## What Changes

- Add a pre-boot launcher state: the window opens with no machine, showing the
  BIOS, disc, and executable paths, a recent-media list, and a Boot action.
- Add a menu bar with `PSX`, `Settings`, and `Help`, whose items depend on
  whether a game is running.
- Add `psx.ini` beside the executable: paths, recent media, video, audio,
  emulation, and memory-card settings, loaded by the windowed application only.
  Precedence is
  defaults < `psx.ini` < argv, so explicit flags still win.
- Add drag and drop: dropping a disc, BIOS, or PS-EXE on the window fills the
  matching launcher row; dropping a disc while a game runs restarts with it.
- Add live settings: pause/resume, reset, fullscreen, integer window scale,
  bilinear filtering, stats overlay, and audio volume/mute. Emulation and
  memory-card settings stay boot-time and become "restart required".
- Surface launch failures in the window instead of only on stderr.
- Add Dear ImGui to the windowed target as the shell's widget layer.
- Rename the binaries for their roles: the windowed application becomes `psx`
  and the headless command-line emulator becomes `psx_cli`, with the build
  targets, presets, test commands, and docs following.

Explicitly out of scope: in-app debugger panels (VRAM, disassembler, registers),
save states, controller remapping, screenshots, OS-native menu bars, and any
change to emulated hardware behavior. The headless `psx` CLI keeps its current
behavior and never reads `psx.ini`.

## Capabilities

### New Capabilities

- `platform/app-shell`: the windowed application's launcher state, menu
  commands, settings model and persistence, and drag-and-drop media insertion.

### Modified Capabilities

- `platform/display`: the window may exist before a machine does, and the
  pre-boot window is sized and letterboxed by the same whole-number rule.
- `platform/host-loop`: the emulation worker may be absent at startup or joined
  in the middle of the process, and a paused session keeps presenting.
- `platform/host-cli`: the windowed application starts with no media and opens
  the launcher instead of reporting missing paths.
- `platform/build-config`: the windowed application is built as `psx` and the
  headless emulator as `psx_cli`.

## Impact

- `externals/CMakeLists.txt`: Dear ImGui pinned to a release tag, built only for
  the windowed application target.
- `src/CMakeLists.txt`, `CMakePresets.json`: the `psx`/`psx_sdl` targets swap
  names, and the ctest commands, preset target lists, and PCH reuse list follow.
- `src/app/`: `main.cpp` becomes an application state machine; `ui.h`/`ui.cpp`
  add the launcher and menu bar; `frontend_sdl.cpp` gains UI init/event/present,
  a settable GPU pointer, and idle redraws.
- `src/platform/`: a new `settings.h`/`settings.cpp` for `psx.ini` load and save;
  `launch.*` gains an error message the shell can display.
- `AGENTS.md` and `docs/`: build and run commands that name the binaries.
- `psx_core` and the headless frontend are untouched beyond the rename: no new
  dependency enters the core, and headless runs stay single-threaded and
  deterministic.
