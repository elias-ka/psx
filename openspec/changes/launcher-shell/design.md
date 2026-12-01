# Design

## Context

See `proposal.md - Why`. The current shape that constrains the approach:

- `src/app/main.cpp` parses argv, calls `launch_prepare()` (which builds the
  persistent arena, BIOS, disc, machine, debug server, traces), then
  `frontend_create()` with a pointer to the machine's GPU, then starts the
  worker that runs `session_run()`. A missing path exits before any window
  exists.
- `frontend_sdl.cpp` owns the window, renderer, streaming texture, audio
  stream, event pump, and the pad snapshot. The picture is drawn with
  `SDL_LOGICAL_PRESENTATION_INTEGER_SCALE` and a nearest-scaled texture.
- `platform/host-loop` holds the invariant that the two threads share only
  published frames, an input snapshot, and lifecycle signals.
- `session_run()` keeps no machine state of its own: `Tty`, the sideload
  state, the boot budget, and the tag dump are locals rebuilt from
  `SessionConfig`.
- `Options` is written in place by `options_parse()`; it does not clear the
  struct first. `launch_prepare()` reports errors by printing to stderr.
- Every target builds with exceptions and RTTI disabled. `psx_core` is
  arena-based and data-oriented; the host layer is less strict but has no
  established heap use.

## Goals / Non-Goals

**Goals:**

- One window that exists before a machine does, with a launcher and menu bar.
- Boot, reset, pause, resume, replace, and return-to-launcher over the existing
  `launch_prepare` / `session_run` / `launch_finish` triad without a command
  channel across threads.
- Settings in `psx.ini` beside the executable, with argv still winning.
- Drag and drop reusing the same media-change path as the menus.

**Non-Goals:**

- Debugger panels, save states, remapping, screenshots.
- Native (OS-drawn) menus, or any macOS-specific work.
- Any change to emulated timing, device behavior, or `psx_core`'s allocation
  model.
- Hot-swapping media without a power-on reset; every media change restarts.

## Decisions

### D1: Dear ImGui as the shell's widget layer

Use Dear ImGui with `imgui_impl_sdl3` and `imgui_impl_sdlrenderer3`, pinned to
an exact v1.92 release tag in `externals/CMakeLists.txt`, built only for the
windowed application target.

- Alternatives: native Win32/Cocoa menus (three platform paths, no widgets, no
  Linux story), Nuklear (SDL backends predate SDL3 and its widget set is thin),
  RmlUi/Qt/Slint (large, and their build assumptions collide with
  `-fno-exceptions -fno-rtti`), hand-rolled (needs its own text rasterizer and
  hit-testing, and grows without bound).
- ImGui is exception-free, RTTI-free, MIT, and immediate mode matches the
  house style: `ui_frame()` reads plain state and returns intents.
- The dependency is added as a compiled static target under `externals/`, which
  already sets `SYSTEM` and `EXCLUDE_FROM_ALL`. `psx_set_compile_options()` is
  not applied to it; the `-fno-exceptions`/`-fno-rtti` flags on its own
  translation units are harmless because ImGui does not throw or use RTTI.
- Deviation from the core rules: ImGui allocates with `malloc` and uses
  `std::string` internally. It lives entirely in `src/app`, linked only into
  the windowed application, so the arena rule for `psx_core` is untouched.
- The shell uses Inter, bundled at `externals/fonts/Inter-Regular.ttf` (SIL OFL)
  and copied next to the binary, so the interface looks the same on every
  machine. A missing file falls back to Segoe UI on Windows, a common sans TTF
  elsewhere, and finally ImGui's bitmap default; the font size follows the
  monitor scale.

### D2: The application state machine lives in `main.cpp`

```
enum class AppState { Launcher, Running, Paused };

main thread owns: AppSettings, Options, Launch, AppState, Frontend
worker thread owns: machine execution inside session_run()
```

`Launch` is owned by the main thread for the whole process. Transitions:

| From | Action | Steps |
| --- | --- | --- |
| Launcher | Boot | `launch_prepare` → `frontend_set_gpu` → `frontend_set_title` → start worker → Running |
| Running | Pause | stop worker (join) → Paused |
| Paused | Resume | start worker → Running |
| Running/Paused | Reset | stop worker → `machine_reset` → start worker |
| Running/Paused | Replace media | stop worker → `launch_finish` → `launch_prepare` → start worker |
| Running/Paused | Return to launcher | stop worker → `launch_finish` → Launcher |
| Launcher | Quit | destroy frontend → exit |

Failure of `launch_prepare` returns to Launcher with the error text; the
process never exits on a bad medium.

### D3: Pause is "join the worker", not a flag

Stopping the worker and starting it again over the same machine is the whole
pause/resume implementation. `session_run()` reconstructs its locals from
`SessionConfig` and resumes at the machine's current PC, so no pause flag, no
condition variable, and no command queue are needed; the host-loop invariant
(shared frames, input, lifecycle) is preserved exactly.

- Audio: `SDL_PauseAudioStreamDevice()` with the worker and
  `SDL_ResumeAudioStreamDevice()` on resume. The device stops consuming, so the
  queued cushion survives the pause and there is no underrun to re-prime.
- Timing: the field deadline is recomputed at the top of each run, so resume
  does not produce a catch-up burst, and the emulated clock does not advance
  while paused.
- Caveats accepted: pausing during the BIOS boot before the sideload hook
  re-arms the sideload boot budget; a `--tag-dump` run would dump again after a
  resume. Both are developer paths and neither changes game behavior.

### D4: Window sizing before a machine exists

The frontend no longer takes a `Gpu const*` at creation. It starts with a
320x240 base image and that same minimum size, opens at the configured scale
(default 1x; 0 still means "fit the desktop"), and adopts the machine's display
area through `frontend_set_gpu()` when a boot succeeds. Because the existing
rules already forbid resizing on a display-mode change, the first boot needs no
special case — it is just another base-image change.

### D5: Settings file and precedence

`psx.ini` lives in `os_executable_dir()`. Format: `[section]` headers, `key =
value` lines, `#`/`;` comments, case-insensitive keys.

```
[paths]      bios, disc, exe
[recent]     0..7 disc or exe paths, newest first
[video]      scale, fullscreen, bilinear, stats
[audio]      enabled, volume
[emulation]  region, jit, fastmem, cache
[cards]      card0, card1
```

- Load: fill a default `Options`, apply `psx.ini` over it, then call
  `options_parse()` over the same struct. The parser only writes fields it
  sees, so argv naturally wins — no presence bitmask is needed. `--audio` is
  added as the inverse of the existing `--no-audio` so the file can be
  overridden in both directions.
- Unknown sections and keys are ignored; an unparseable value keeps the
  default and appends a line to a status list the launcher displays.
- Relative paths are resolved against the working directory, exactly like the
  CLI; the file dialogs produce absolute paths, so hand-edited values are the
  only relative case.
- Save: rewrite the whole file on change. Write to `psx.ini.tmp` then replace
  via `os_file_replace()`, so a crash cannot truncate the settings. If the
  executable's directory is not writable, report once and keep running with
  in-memory settings.
- Data layout: `AppSettings` holds `Str` views into a small application arena
  (`arena_create(1 MiB)`) created in `main()` and destroyed at exit. `Options`
  points at the same strings, so `Launch` and `Options` lifetimes are unchanged.

### D6: Live versus boot-time settings

| Setting | Applied by |
| --- | --- |
| scale | `SDL_SetWindowSize` at a whole multiple of the current base image |
| fullscreen | `SDL_SetWindowFullscreen` |
| bilinear | `Gpu.filter_bilinear`, published to the worker |
| stats | `frontend_stats_enable` |
| volume, mute | `SDL_SetAudioStreamGain` on the stream |
| region, JIT, fastmem, cache, cards | next `machine_create` |

`Gpu.filter_bilinear` is the one field written by the main thread and read by
the worker, so both sides access it through `std::atomic_ref` rather than
changing its type; the debug-state schema keeps seeing a plain `bool`.

### D7: Drag-and-drop reuses the media path

`SDL_EVENT_DROP_FILE` carries an absolute UTF-8 path. Classification:

| Kind | Rule |
| --- | --- |
| BIOS | `.bin` of exactly `BUS_BIOS_SIZE` |
| disc | `.cue`, `.iso`, or any other `.bin` |
| executable | `.exe` |
| other | reported, ignored |

While running or paused, a disc drop goes through the same "replace media" row
as `Open Disc…`; in the launcher it fills the matching row without booting.

### D8: Rendering order

Per main-loop iteration: `ImGui_ImplSDL3_NewFrame` → clear → draw the last
uploaded game texture under integer logical presentation → disable logical
presentation → `ImGui_ImplSDLRenderer3_RenderDrawData` in window coordinates →
restore → present. The frontend keeps a `has_content` flag so a paused or
pre-boot window redraws instead of early-returning, and the UI is never scaled
by the game's integer factor.

### D9: Input gating

`frontend_pad_buttons()` publishes `PAD_BUTTONS_RELEASED` whenever
`ImGui::GetIO().WantCaptureKeyboard` is set, so typing a path or using arrow
keys in a menu does not drive the emulated pad. The worker still reads only the
published snapshot.

### D10: Launch errors reach the window

`Launch` gains a `Str error` in its persistent arena. Each failure path in
`launch_prepare()` sets it and keeps its existing stderr line; `psx_cli` prints
the message as before, `psx` shows it in the launcher.

### D11: The windowed application takes the plain name

The windowed application target becomes `psx` and the headless emulator becomes
`psx_cli`; test, benchmark, and debug-client targets keep their `psx_` prefix.
The rename lands before any shell work so every later task and doc uses the
final names.

- Rationale: with a launcher, the windowed application is the normal way in and
  deserves the plain name; the frontend that needs a terminal says so.
- Mechanics: `add_executable`, `target_link_libraries`, the preset target list,
  the PCH reuse list, ctest `COMMAND` references, `AGENTS.md`, and `docs/`. No
  source file mentions either name, so nothing under `src/*.cpp` changes.
- Alternatives: keeping both names (confusing help text and scripts) or renaming
  the auxiliary tools too (churn with no benefit).
- Rollback: scripts that invoked `psx_sdl` must switch to `psx`; there is no
  compatibility shim, because a stale harness should fail loudly.

## Risks / Trade-offs

- [ImGui texture and logical presentation interplay] → build the UI pass with
  logical presentation disabled and verify at 1x/2x/fullscreen on Windows;
  letterbox bars must stay UI-free.
- [A third-party UI dependency in the app target] → pinned tag, compiled only
  into the windowed application, never linked into `psx_core` or the test
  binaries.
- [Pause latency] → joining the worker costs at most one field (about 33 ms);
  acceptable for a menu action.
- [Stopping the worker on every media change] → restart is the intended
  semantic; no state is expected to survive a disc swap.
- [Executable directory is read-only] → settings stay in memory, one banner is
  shown, and the run continues.
- [`psx.ini` written by the app and edited by hand] → the loader is
  fail-closed per key and never rewrites the file until a setting changes.
- [Live filter toggle races the rasterizer] → `std::atomic_ref<bool>` on both
  accesses; no layout change.

## Migration Plan

No data migration. With no `psx.ini` the defaults match today's behavior and
the first settings change creates the file. Rolling back means deleting the
file and reverting the commit series; nothing else reads it.

## Open Questions

- Exact ImGui release tag: pinned to `v1.92.9b` in `externals/CMakeLists.txt`.
- Whether a fullscreen toggle should also hide the menu bar: defer until the
  shell is usable; it does not affect the specs.
