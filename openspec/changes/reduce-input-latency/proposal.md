# Proposal

## Why

Playing Crash Bandicoot (NTSC, 60 Hz display) shows a constant input delay of
roughly two to four fields. Tracing the path shows two removable host-side
quantization legs: keyboard state is snapshotted only on the main thread
after each event pump, so a press that lands while the main thread is blocked
in a vsync-bound present waits up to a refresh before the worker can see it;
and presentation always waits for vsync on a phase unaligned with the
worker's wall-clock field pacing. The remaining legs (the game's own
per-field poll and reaction) are guest behavior and stay.

## What Changes

- **Input sampling leaves the present path.** The emulation worker refreshes
  controller state itself (per field, before emulation) instead of relying on
  the main thread's post-pump snapshot, so a press is visible at the next
  guest poll regardless of what presentation is doing. Feasibility of pumping
  SDL from the worker thread is spiked first; if that proves unsafe on a
  supported platform, the fallback is to stop presenting redundantly (present
  only on a new frame or a shell redraw need) so the main thread spends less
  time blocked in vsync and returns to pumping sooner.
- **Low-latency present mode.** A presentation setting disables vsync
  (`SDL_SetRenderVSync(…, 0)`), applied live and persisted like other
  presentation settings. Default remains vsync on; the mode trades possible
  tearing/judder from the 59.82 Hz guest field rate against a 60 Hz panel
  for lower presentation latency.
- Guest-visible input semantics are unchanged: the SIO0 latch-at-address-byte
  behavior, per-packet consistent button bytes, ImGui keyboard capture
  forcing released buttons, and headless determinism all stay as they are.

Out of scope: run-ahead (needs frame save/restore infrastructure), an input
edge queue so sub-frame taps are never lost (separate correctness follow-up;
the reported symptom is constant delay, not dropped inputs), aligning worker
pacing to display vsync, and any change to audio pacing or guest poll timing.

## Capabilities

### New Capabilities

<!-- None. This change shrinks host-side latency within the existing
     host-loop/display/app-shell capabilities. -->

### Modified Capabilities

- `platform/host-loop`: controller sampling is no longer tied to the main
  thread's event-pump cadence, and presenting every main-loop iteration is
  relaxed to presenting when a new frame or a shell redraw requires it.
- `platform/display`: presentation sync (vsync) becomes selectable, default
  on, with vsync-off presenting without waiting for the refresh.
- `platform/app-shell`: the sync choice is a presentation setting that
  persists in `psx.ini` and applies live.

## Impact

- Affected code: `src/app/frontend_sdl.cpp/.h` (keyboard sampling entry points,
  renderer vsync, present cadence), `src/app/main.cpp` (worker/main wiring,
  settings application), `src/app/ui.cpp` (settings toggle), `src/platform/session.cpp`
  (sampling point in the field loop if worker-side), `src/emulator/sio0.cpp`
  only if the read point moves (expected: no change).
- Guest-visible behavior: none. Emulated state, cycles, audio pacing, and the
  SIO0 pad protocol (`ps1_docs/sio/controllersandmemorycards/`) are unchanged;
  only host wall-clock alignment of when a physical press becomes visible
  changes.
- Platform risk to retire in design/spike: SDL event pumping and keyboard
  state reads from a non-main thread (Windows/Linux primary, macOS caution).
- No new dependencies; no changes to headless/CLI deterministic runs.

## Hardware and timing references

- `ps1_docs/sio/controllersandmemorycards/` — pad transfer and latch semantics
  the host must preserve.
- `ps1_docs/system/memorymap.md` — SIO0 register space (context only).
