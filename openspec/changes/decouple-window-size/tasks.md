# Tasks

## 1. Options and settings plumbing

- [x] 1.1 Add `parse_i32_range` to `src/core/parse.h` beside `parse_u32_range`, rejecting a leading `+` and out-of-range values; verify the `psx` and `psx_cli` targets still build.
- [x] 1.2 Add `window_x`, `window_y`, `window_width`, `window_height`, `window_geometry_set`, and `scale_set` fields to `Options` in `src/platform/options.h`; verify the build.
- [x] 1.3 Parse `[video] window_x/y/width/height` in `src/platform/settings.cpp` (geometry counts as set when width and height are present) while keeping the legacy `scale=` parse, and stop writing `scale=` in `settings_save`, writing the four `window_*` keys instead when geometry is set; verify a save/load round-trip by hand on a scratch `psx.ini` and that the targets build.
- [x] 1.4 Record `scale_set` when `--scale` is parsed in `src/platform/options.cpp` and update the `--scale` help text to say it sizes the window for that run and overrides saved geometry; verify `psx --help` prints the new text and exits before creating a window.

## 2. Frontend placement and presenter

- [x] 2.1 Add the `FrontendWindowPlacement` struct and geometry cache to `src/app/frontend_sdl.{h,cpp}`, seeded from the created window and refreshed on window resized/moved events unless fullscreen, minimized, or maximized, plus a `frontend_window_geometry` getter; verify the `psx` target builds.
- [x] 2.2 Rework `frontend_create` to resolve the initial placement (validated saved geometry first unless the scale was explicitly requested, otherwise the existing fit-to-desktop scale policy against the 320x240 base), create the window and renderer through SDL properties, and set a fixed 320x240 minimum size; verify the `psx` target builds and an argument-less launch opens the launcher at 640x480 with no saved geometry.
- [x] 2.3 Replace SDL logical presentation in `frontend_present` with a manually computed centered destination rect (largest whole multiple that fits the render output, fractional fit below 1x), removing the base-image minimum-size update on mode change and the shell's presentation toggle; verify a running game stays whole-pixel at several window sizes and a window shrunk below the base image still shows the whole picture.
- [x] 2.4 Keep `frontend_set_scale` as the one-shot resize (fit policy shared with creation) and refresh the geometry cache after it resizes; verify choosing sizes from the menu path resizes once and later drags are not reverted by the frontend.

## 3. Shell wiring

- [x] 3.1 Replace the Scale combo in `src/app/ui.cpp` with a Settings > Video > Window Size submenu (Fit desktop, 1x..8x) that sets a new `UiCommand::window_scale_request` instead of editing `Options`, and remove the old scale setting row; verify the `psx` target builds.
- [x] 3.2 In `src/app/main.cpp`, stop calling `frontend_set_scale` from `app_apply_live_settings`, apply `window_scale_request` as a one-shot resize when commands are applied, and pass the saved placement plus the explicit-scale flag into `frontend_create`; verify fullscreen/volume still apply live and a Window Size choice resizes immediately.
- [x] 3.3 Sync the frontend's windowed geometry into `Options` and the saved-options snapshot each loop and on the exit path (marking settings dirty when it changes, excluding the `scale` field), so the coalesced save persists it; verify by resizing/moving the window, closing, and relaunching at the same geometry, and by checking a fullscreen session does not change the remembered windowed geometry.

## 4. Integration verification

- [x] 4.1 Run `cmake --build --preset x64-windows-rel --target psx_cli psx psx_test psx_test_cpu psx_test_peterlemon` and `ctest --test-dir out/build/x64-windows -R psx --output-on-failure`; verify both succeed.
- [x] 4.2 Validate the change with `openspec validate decouple-window-size --strict` and confirm no spec scenario in `platform/display` or `platform/app-shell` contradicts the built behavior (saved geometry, fractional below 1x, fixed minimum, one-shot scale); fix any drift found in the same commit series.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived result.
