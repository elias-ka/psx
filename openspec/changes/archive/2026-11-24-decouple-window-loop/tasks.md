# Tasks

## 1. Split capture from presentation, still single-threaded

- [x] 1.1 Split `frontend_present` into `frontend_capture`, which reads the
      display area and converts it into the private `rgba` buffer, and
      `frontend_present`, which uploads a finished rectangle and presents it.
      Keep the current loop calling both, in order. Verify the window still
      shows the SCE boot and PlaySong with no visible change.
- [x] 1.2 Add the shared frame buffer, its width and height, and the mutex to
      `Frontend`; publish from `frontend_capture` and upload from
      `frontend_present`. Verify a single-threaded run presents the same picture
      and that a minimised window still skips presentation.

## 2. Handoff, input snapshot, and wake event

- [x] 2.1 Add `has_frame`, `frame_event_pending`, `running`, and `failed`
      atomics and a coalesced `SDL_EVENT_USER` wake. Verify the main loop can
      wait on events and present one frame per wake with no busy spin.
- [x] 2.2 Publish controller state from the main thread after each
      `frontend_pump` and make `host_pad_buttons` read the atomic snapshot.
      Verify a key press changes the emulated controller at the next poll.
- [x] 2.3 Have the presenter update the logical presentation and window minimum
      size when the published width or height changes, without reading the GPU.
      Verify a display-mode change from 320x240 to 512x240 re-letterboxes
      correctly.

## 3. Move the windowed loop to the worker

- [x] 3.1 Move the BIOS boot, `machine_run`, TTY polling, sideload handling,
      audio top-up, capture, and tag/trace dumps into a worker function. Keep
      the headless path on the calling thread. Verify the worker starts after
      `frontend_create` and that `--headless` creates no thread.
- [x] 3.2 Replace the windowed main loop with pump/present: handle quit,
      resize, focus, and the frame event; stop and join the worker before
      `frontend_audio_close`, window destruction, or `SDL_Quit`. Verify closing
      during a drag exits cleanly.
- [x] 3.3 Propagate a failed sideload from the worker to the main loop. Verify
      a bad PS-EXE exits non-zero after the join and does not hang.
- [x] 3.4 Keep `--audio-stats` working across the join: the worker records the
      counters, the main thread prints them after it joins. Verify the printed
      frame, depth, and trim counts appear on close.

## 4. Verification

- [x] 4.1 Build `psx2`, `psx2_test`, `psx2_test_cpu`, `psx2_test_peterlemon`,
      and `psx2_test_spu` with the `x64-windows-rel` preset, then run
      `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` and
      confirm every test passes.
- [x] 4.2 Capture the SPU WAVs in cycle mode before the worker change
      (`--dump-wav out/audio/hostloop-baseline`) and again after it, then
      compare SHA-256; headless output must be byte-identical.
- [x] 4.3 Drag the window for 0.1 s, 1 s, and 5 s with PlaySong and the SCE
      boot: audio must not gap, the game must keep running, and the picture
      must resume at the live frame. Verify with `--audio-stats` and a visible
      frame change.
- [x] 4.4 Open the window during the BIOS boot and move it before the first
      frame: the window must move and paint without an "unresponsive" state.
- [x] 4.5 Exercise a resize, Alt+Space system menu, and minimize/restore while
      audio plays: sound must continue and the picture must return to the live
      frame.
- [x] 4.6 Leave the window idle for ten seconds and confirm low CPU use, with
      no present loop when no frame is ready. Record the idle percentage.

## Workflow follow-up

- Archive the change after the review requirements are satisfied.
- Confirm the archived `platform/host-loop` spec matches the implemented
  thread boundary and accepted drag behavior.
