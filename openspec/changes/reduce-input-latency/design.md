# Design

## Context

See proposal.md for motivation. Current state, traced end to end:

- The main thread owns the window (`src/app/main.cpp:610` loop):
  `frontend_wait` blocks in `SDL_WaitEventTimeout(…, 100)`, drains the event
  queue with `SDL_PollEvent`, then snapshots keyboard state into the
  `pad_buttons` atomic (`frontend_sdl.cpp:711`) — the only writer.
  `frontend_present` then uploads the newest captured frame and calls
  `SDL_RenderPresent` with vsync forced on (`frontend_sdl.cpp:625,920`), so
  the main thread can block up to one refresh inside each iteration. A press
  during that block is not snapshotted until the next iteration pumps it.
- The worker thread runs `session_run` (`src/platform/session.cpp:140`):
  per field it syncs audio, emulates until `gpu.frame_ready` (field wrap in
  guest time, `gpu.cpp:244`), captures VRAM to a one-frame mailbox
  (`frontend_capture`, `frontend_sdl.cpp:738`), posts a wake event, then
  sleeps to `frame_start + field_duration` via `SDL_DelayPrecise`.
- The guest sees input only at SIO0 polls: the pad callback
  (`app_pad_input`, `main.cpp:76`) is read live per byte on the worker, but
  only the value at the packet address byte (`0x01`) is latched
  (`sio0.cpp:163`, `pad_receive`) and emitted in the following bytes. The
  emulator imposes no poll rate; Crash Bandicoot (NTSC) polls about once per
  field, so legs "snapshot → latch" and "latch → drawn frame" are guest-side
  and out of reach without run-ahead.
- The frontend's keyboard mapping reads ImGui's `WantCaptureKeyboard` on the
  main thread to force released buttons while the shell wants the keyboard
  (`frontend_sdl.cpp:932`). ImGui state is main-thread-only.

Latency budget at 60 Hz NTSC (~16.7 ms field): press→snapshot up to 1 refresh
(present block), snapshot→guest latch up to 1 field (poll phase),
latch→capture up to 1 field (game sequencing), capture→scanout up to 1
refresh (vsync phase unaligned with the worker's wall-clock pacing; guest
59.82 Hz vs 60 Hz panel drifts slowly). This change attacks the first and
last legs only.

Constraints from config.yaml apply: no heap allocation growth in the core,
plain functions/data, no exceptions/RTTI. All changes here are in `src/app/`
and the host hooks in `src/platform/session.cpp`; emulator timing, cycle
counts, and SIO0 semantics are untouched.

## Goals / Non-Goals

**Goals:**

- A key press is visible to the next guest poll without waiting for the main
  thread to finish presenting, removing up to one refresh of quantization.
- Offer a presentation mode that does not wait for the display refresh, as an
  explicit, persisted, live-applied setting (default unchanged).
- Keep every existing behavior: ImGui keyboard capture forces released
  buttons, shell/launcher still redraw on interaction, headless runs stay
  single-threaded and deterministic, audio pacing unchanged.

**Non-Goals:**

- Run-ahead or any emulation of future frames.
- Input edge latching so sub-snapshot-interval taps are preserved (correctness
  follow-up; the reported symptom is constant delay, not dropped inputs).
- Aligning worker pacing to display vsync phase, or changing guest field
  duration / PAL-NTSC timing.
- Gamepad support changes (none in scope; keyboard path only).

## Decisions

### D1 - Spike worker-side keyboard sampling first; gate the design on it

Question: can the worker thread pump SDL events and read keyboard state
without racing the main thread's pump (`frontend_wait` drain + ImGui event
processing)? The spike reads the vendored SDL3 headers for the threading
contracts of `SDL_PumpEvents`/`SDL_GetKeyboardState`, then runtime-probes on
Windows (primary platform): worker pumps/reads per field while the shell
opens menus, types in fields, drags the window, and a game runs for a minute;
success criteria are no crash/hang, shell events still processed normally,
and no missed key releases.

If the spike passes, sampling moves into the pad callback path on the worker
(`frontend_pad_state` pumps and snapshots, or a per-field sample at the top
of `session_run` via a host hook — the spike picks based on measured pump
cost; per-poll sampling in the callback is fresher, per-field is cheaper and
still ahead of any poll later in the field). The ImGui
`WantCaptureKeyboard` read cannot move to the worker: the main thread
publishes it as an atomic flag each pump and the worker snapshot combines
that flag with the SDL keyboard state.

If the spike fails on a platform, the fallback for that platform is D2
(present cadence) plus D3 (vsync-off setting), accepting the remaining
snapshot quantization; the main-thread snapshot stays as the publish path.
Sampling selection becomes per-platform at frontend creation, not runtime
probing.

Alternatives considered: a dedicated input thread pumping events (same SDL
threading question, plus another thread; only worth it if worker sampling
fails but a pump thread is demonstrably safe); SDL event watchers (callbacks
fire during pumps on whichever thread pumps, so they inherit the same
constraint and still don't run during a vsync-blocked present).

### D2 - Present only when something changed (fallback and general hygiene)

`frontend_present` currently runs every main-loop iteration and
`SDL_RenderPresent` blocks on vsync even when re-presenting the identical
texture. Track dirty state: a new captured frame, or any event drained in
`frontend_wait` (resize/activate/shell interaction), marks the window dirty;
the main loop presents only when dirty and clears the flag. Paused and
launcher states still redraw because their interactions arrive as events.

Rationale: reduces the time the main thread spends blocked in vsync between
snapshots. During active play most iterations have a new frame, so the gain
there is small — this is the fallback leg, not the primary fix. It must not
break the `platform/host-loop` scenarios (paused game stays visible, launcher
draws with no frame): both are event-driven redraws, which the dirty flag
covers.

### D3 - Vsync as a live presentation setting

Add a boolean presentation setting (default on), following the existing
scale/fullscreen pattern: persisted in `psx.ini`, toggleable in the Settings
UI, applied immediately via `SDL_SetRenderVSync(renderer, on ? 1 : 0)` (SDL3
allows changing it at runtime), and overridable from the command line in the
same style as `--scale` if the options plumbing makes that the natural fit.
Off is opt-in relief, not the new default: on Windows the compositor may
still quantize flips to the refresh, and at 59.82 Hz guest vs 60 Hz panel the
mode can judder or tear.

### D4 - Verification is a recorded manual A/B protocol, not a unit test

There is no existing harness that can measure wall-clock input latency
headlessly, and SDL thread behavior is manual-smoke territory. Verification
for this change:

- Build all targets; `ctest -R psx` must stay 20/20 (settings parsing covered
  by following the existing app-option test patterns in `src/tests/`).
- Spike outcome recorded in the commit/PR description with the SDL header
  evidence and platform results.
- Manual protocol on the reporting setup (60 Hz, NTSC Crash Bandicoot):
  same ROM/display, A = vsync on + current sampling, B = new sampling +
  vsync on, C = new sampling + vsync off; note perceived delay change and any
  tearing/judder at C. Expected: B removes up to ~1 field vs A; C may remove
  part of another, compositor permitting.

## Risks / Trade-offs

- [Concurrent SDL pumping corrupts event state or starves the shell] →
  Spike-gated (D1); worker sampling never consumes queued events, only pumps
  OS state in, and the fallback keeps the proven main-thread path. Shell
  interaction is part of the spike's pass criteria, not an afterthought.
- [ImGui data race via worker-side sampling] → Worker reads only an atomic
  publish of `WantCaptureKeyboard` written by the main thread; ImGui itself
  is never touched off-thread.
- [Present-on-dirty misses a redraw (static shell animations, cursor blink)]
  → Dirty is set by any drained event and by new frames; if the shell gains
  time-based animation later it must set dirty itself. Paused/launcher
  scenarios are in the spec delta and the manual smoke list.
- [Vsync-off judder/tearing reads as a regression] → Opt-in setting, default
  unchanged, documented in the UI label and proposal.
- [macOS event rules differ] → Per-platform gating from the spike; macOS may
  ship with the fallback path only.

## Migration Plan

No file formats change except one new `psx.ini` key with a default (absent or
unparseable → vsync on, per existing damaged-settings behavior). Rollback is
per-commit revert: sampling, present cadence, and the setting are independent
commits, each revertible without touching stored settings (an unused ini key
is harmless to older builds).

## Open Questions

- Per-field vs per-poll sampling point — resolved by spike measurements
  (pump cost) during implementation; either satisfies the spec.
- Whether a `--vsync` CLI flag is worth adding alongside the ini/UI setting —
  decide by mirroring how `--scale` is plumbed; not spec-visible beyond the
  app-shell override pattern.
- Measured gain on the reporting setup (60 Hz NTSC) — answered by the D4
  manual protocol during implementation, recorded in the PR/commit notes.
