# Tasks

## 0. Rename the frontends (M0)

- [x] 0.1 Rename the targets in `src/CMakeLists.txt`: the windowed app becomes `psx`, the headless emulator becomes `psx_cli`, and the PCH reuse list follows. Update `CMakePresets.json` and every ctest `COMMAND` that names the old binaries. Verify `cmake --preset x64-windows`, `cmake --build --preset x64-windows-rel`, and `ctest --test-dir out/build/x64-windows -R psx --output-on-failure` succeed, and that `bin/` contains `psx` but no `psx_sdl`.
- [x] 0.2 Update the commands in `AGENTS.md`, `docs/debugging.md`, and `docs/debug-state.md` to the new binary names. Verify each documented build, test, and run command executes as written.
- [x] 0.3 Verify the split: `psx --help` lists the windowed options and `psx_cli --help` lists only headless options, `psx_cli` runs a headless capture, and `psx` opens a window.

## 1. Dependency and frontend plumbing (M1)

- [x] 1.1 Add Dear ImGui to `externals/CMakeLists.txt`: `CPMAddPackage` with `DOWNLOAD_ONLY`, an `imgui` static target over `imgui.cpp`, `imgui_draw.cpp`, `imgui_tables.cpp`, `imgui_widgets.cpp`, `backends/imgui_impl_sdl3.cpp`, `backends/imgui_impl_sdlrenderer3.cpp`, `SYSTEM` include, pinned v1.92 tag. Verify `cmake --preset x64-windows` then `cmake --build --preset x64-windows-rel --target psx` succeeds and `psx_cli`, `psx_test`, `psx_test_cpu` link without ImGui.
- [x] 1.2 Initialize and shut down ImGui in `frontend_sdl.cpp`: context, SDL3 and SDLRenderer3 backends, DPI scale from `SDL_GetWindowDisplayScale`, and destruction order after the worker is joined and before the renderer. Verify the window still opens and closes cleanly with `psx --cd <disc> --bios <bios>`.
- [x] 1.3 Process shell events: call `ImGui_ImplSDL3_ProcessEvent` from `frontend_wait` and draw a frame in the main loop after the game texture with logical presentation disabled for the UI pass. Verify an empty menu bar renders at 1x, 2x, and fullscreen and that the letterbox area shows no UI.
- [x] 1.4 Gate the pad snapshot: `frontend_pad_buttons` returns `PAD_BUTTONS_RELEASED` while `ImGui::GetIO().WantCaptureKeyboard` is set. Verify with a running game that arrow keys in an open menu do not change the published pad state.

- [x] 1.5 Load the interface font: the bundled Inter (`externals/fonts/Inter-Regular.ttf`, copied next to the binary) with Segoe UI, a common sans TTF, and ImGui's default as fallbacks; size it by the monitor scale. Verify the shell draws with Inter at 1x and 3x.

- [x] 1.6 Apply the dark-grey theme (`ui_apply_style`): colours, 5-6 px rounding, padding, and pill toggles for the settings booleans. Verify the launcher and Settings menus render with the theme and a toggle flips without closing its submenu.

## 2. Application state machine and launcher (M2)

- [x] 2.1 Frontend owns no GPU at creation: drop the `Gpu const*` parameter, add `frontend_set_gpu()`, `frontend_set_title()`, and a `has_content` flag so `frontend_present` redraws the last frame when no new one is pending. Verify the app builds and an existing `psx --cd … --bios …` run still shows the game.
- [x] 2.2 Launch error surface: add `Str error` to `Launch`, set it on every `launch_prepare` failure while keeping the stderr line, and print it from `psx_cli`. Verify `psx_cli` with an unreadable disc prints the same message as before and `psx` can read the message back.
- [x] 2.3 Add the `AppState` machine to `src/app/main.cpp` with `Launcher`, `Running`, and `Paused`, owning `Launch` on the main thread. Verify `psx` with no arguments opens the launcher and does not start emulation, and that `psx --cd … --bios …` boots directly.
- [x] 2.4 Launcher screen in `src/app/ui.h`/`ui.cpp`: BIOS, disc, and executable rows, a recent list placeholder, Boot action, and the validation messages for a missing BIOS or missing media. Verify each validation case is shown and Boot stays unavailable.
- [x] 2.5 File dialogs: `SDL_ShowOpenFileDialog` for disc (`.cue`, `.iso`, `.bin`), executable (`.exe`), and BIOS, with the result applied on the main thread. Verify a picked disc updates the launcher and boots.
- [x] 2.6 Session commands: pause joins the worker and pauses the audio stream, resume restarts both, reset calls `machine_reset` and restarts the worker, return-to-launcher calls `launch_finish` and shows the launcher. Verify each transition on a running game, including that the picture stays visible while paused.
- [x] 2.7 State-aware menu bar for `PSX`, `Settings`, and `Help`, offering only commands valid for the current state. Verify the launcher shows no pause or reset item and a running game shows no Boot item.
- [x] 2.8 Regression check: `ctest --test-dir out/build/x64-windows -R psx --output-on-failure` passes, including `psx_app_scale_range`, `psx_app_help`, and `psx_cli_rejects_window_option`.


## 3. Settings persistence (M3)

- [x] 3.1 Platform helpers in `core/base.h` and both platform translation units: `os_executable_dir`, `os_file_replace`, and `os_file_size`. Verify the Windows build compiles and that the executable directory resolves for `out/build/x64-windows/bin/psx.exe`; keep the POSIX implementation compiling in the Linux preset.
- [x] 3.2 `src/platform/settings.h`/`settings.cpp`: default `Options`, `psx.ini` loader with sections, comments, unknown-key tolerance, and per-key fail-closed values, plus `settings_to_options`. Verify a crafted `psx.ini` sets scale, region, cards, and recent paths, and a malformed value leaves its default and reports a line.
- [x] 3.3 Command-line precedence: parse argv over the loaded `Options`, add `--audio` as the inverse of `--no-audio`, and confirm an explicit flag wins over the file. Verify `psx.ini` scale 3 plus `--scale 2` yields 2, and no flag yields 3.
- [x] 3.4 Save on change: rewrite `psx.ini` through a temp file and `os_file_replace`, create it when missing, and report once when the executable directory is read-only. Verify the file appears after the first setting change and the app still runs from a read-only directory.
- [x] 3.5 Settings menus: video (scale, fullscreen, bilinear, stats), audio (enabled, volume), emulation (region, JIT, fastmem, cache), and memory cards, with boot-time items marked restart-required while running. Verify live items change the running game and boot-time items change only the next boot.
- [x] 3.6 Recent media: record disc and executable paths newest-first, cap at eight, and offer them in the launcher and the `PSX` menu. Verify two boots appear in order after a restart.
- [x] 3.7 Confirm `psx_cli` never reads or writes `psx.ini`: record the file's timestamp, run a headless capture, and verify the timestamp and contents are unchanged.
- [x] 3.8 Document the file in `docs/launcher.md`: every section and key, precedence, relative-path rule, and the restart-required list. Verify the documented `psx.ini` example loads without warnings.

## 4. Drag and drop (M4)

- [x] 4.1 Handle `SDL_EVENT_DROP_FILE` with the classification rules (BIOS by 512 KiB `.bin`, disc by `.cue`/`.iso`/other `.bin`, executable by `.exe`, everything else reported) and route drops through the media-change path. Verify each kind with a real file and confirm an unknown file changes nothing.
- [x] 4.2 Verify a disc dropped in the launcher fills the disc row without booting, and a disc dropped while running replaces the game through the restart path with the new title.
- [x] 4.3 Extend `docs/launcher.md` with drag-and-drop rules. Verify the documented behaviour matches what the window does.

## 5. Integration checks

- [x] 5.1 Full build of `psx`, `psx_cli`, `psx_test`, `psx_test_cpu`, and `psx_test_peterlemon`, then `ctest --test-dir out/build/x64-windows -R psx --output-on-failure`. Verify all existing tests still pass.
- [x] 5.2 Manual matrix: launcher with no arguments, direct argv boot, pause/resume, reset, media replacement, return to launcher, settings persistence across a restart, fullscreen, scale change, and drag and drop. Verify each behaves as its spec scenario describes.
- [x] 5.3 Run `openspec validate "launcher-shell" --strict` and fix any scenario or requirement warnings.
- [x] 5.4 Confirm `psx_core` gained no dependency and still builds with `-DPSX_BUILD_SDL=OFF`. Verify the CLI-only configuration builds.

## Workflow follow-up

- Commit each milestone (M0–M4) as its own small commit series once its build and checks pass.
- Archive the change with `openspec archive "launcher-shell"` once the user has reviewed the result.
- Verify the archived specs under `openspec/specs/platform/app-shell`, `display`, `host-loop`, `host-cli`, and `build-config`.





