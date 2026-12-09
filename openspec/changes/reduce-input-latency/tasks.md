# Tasks

## 1. Spike: worker-side SDL keyboard sampling feasibility

- [x] 1.1 Read the vendored SDL3 headers for `SDL_PumpEvents`/`SDL_GetKeyboardState` threading contracts and record the outcome (safe / unsafe + evidence) in the commit message for this group; verify the conclusion cites specific header lines or SDL docs in-repo.
- [x] 1.2 Runtime-probe on Windows: pump and read keyboard state from the worker thread per field while a game runs and the shell is exercised (menus, text field, window drag); verify no crash/hang, shell events still processed normally, and no stuck keys on release.

## 2. Input sampling independent of presentation

- [x] 2.1 If the spike passes: move keyboard sampling to the worker (per-poll in the pad callback or per-field hook, per spike cost) including an atomic publish of ImGui's `WantCaptureKeyboard` from the main thread, keeping the main-thread snapshot as fallback where the spike failed; verify the `x64-windows-rel` build of `psx` and `psx_test` succeeds. (Not taken: spike failed, see 1.1/1.2 evidence; fallback below is the implementation.)
- [x] 2.2 If the spike fails on a platform: implement present-on-dirty cadence in `frontend_present`/main loop (present only on a new frame or drained shell event) for that platform instead, keeping paused/launcher redraws event-driven; verify the `x64-windows-rel` build succeeds and the paused/launcher windows still redraw on interaction.
- [x] 2.3 Manual smoke while a game runs in the windowed app: keys registered during window drags and menu typing still force released buttons in-game, and shell input remains responsive; verify with `ctest -R psx` passing (headless paths untouched). (Confirmed by user on the 60 Hz NTSC setup.)

## 3. Presentation sync setting

- [x] 3.1 Add the sync setting end to end following the existing presentation-settings pattern: default on, persisted in `psx.ini`, UI toggle in Settings, applied live via `SDL_SetRenderVSync`, command-line override if the options plumbing follows the `--scale` pattern; verify the `x64-windows-rel` build of `psx` succeeds.
- [x] 3.2 Add/extend settings coverage next to the existing app-option tests (`x64-windows-rel` `psx_app_*` ctest pattern): default is on, a stored off survives restart, toggling applies without restart; verify with `ctest -R psx_app`.

## 4. Latency verification

- [x] 4.1 Run the manual A/B protocol on a 60 Hz NTSC setup (vsync on + old sampling vs new sampling vs sync off) and record perceived delay change and any tearing/judder in the commit/PR description; verify the run completes a minute of play per mode with no shell or audio regressions. (User ran the protocol: works well — no shell/audio regressions reported.)
- [x] 4.2 Full regression pass: build all targets (`cmake --build --preset x64-windows-rel --target psx_cli psx psx_test psx_test_cpu psx_test_peterlemon psx_bench`) with no new warnings, then `ctest --test-dir out/build/x64-windows -R psx --output-on-failure` (20/20) and PeterLemon manifest (29/29, exit 0).

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived result: main specs for `platform/host-loop`, `platform/display`, and `platform/app-shell` reflect the deltas.
