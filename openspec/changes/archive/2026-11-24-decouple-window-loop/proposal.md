# Proposal

## Why

The windowed emulator is one thread: it emulates a field, presents it, paces,
and produces audio. A native title-bar drag enters the operating system's modal
move loop, so none of that runs. Audio drains the three-field queue in about
50 ms and the picture stops, even though the window still follows the cursor.
Running emulation and audio production on a worker thread keeps the game and
the sound alive through a drag, a resize, a system menu, or any other event-loop
block, and keeps the window from being marked unresponsive during the BIOS boot.

## What Changes

- Move the windowed emulation loop to a worker thread: boot, `machine_run`,
  TTY and sideload handling, the host audio clock, GPU-to-RGBA conversion, and
  the tag/trace dumps.
- Keep the main thread on window work: event pump, input snapshot, texture
  upload, and presentation. The main thread waits for frames instead of
  sleeping on the field deadline.
- Introduce a latest-wins frame handoff. The worker converts a finished field
  into a back buffer and publishes it; the main thread uploads and presents the
  newest published frame. When the presenter is behind, frames are dropped, not
  queued.
- Publish controller state as a snapshot taken on the main thread after each
  event pump, so the worker never reads SDL input state.
- Add a clean lifecycle: stop and join the worker before destroying the audio
  stream, window, or SDL, and propagate a failed sideload to the main loop.
- Keep headless runs and every test runner single-threaded. The core, its
  scheduler, and the host audio clock stay unchanged.

Accepted behavior: during a native title-bar drag the window moves and the game
runs, but the picture remains the last presented frame until the drag ends,
because the operating system owns the main thread until the move finishes.
Audio and emulation are continuous throughout.

Out of scope: a custom or borderless drag that keeps the picture animating
during the move, platform window-procedure subclassing, threading the core or
the SPU, locks in the emulator, pausing emulation on focus loss, multiple
windows, and any change to the frozen v1 emulator.

## Capabilities

### New Capabilities

- `platform/host-loop`: the boundary between the window event loop and
  emulation: main-thread events and presentation, worker-thread emulation and
  audio production, frame handoff, input snapshots, and shutdown.

### Modified Capabilities

None. `platform/host-audio` and `platform/display` keep their current
requirements; this change makes their existing behavior hold while the window
loop is blocked.

## Impact

Affected code:

- `src/v2/main.cpp`: the windowed `run` path splits into a worker loop and a
  presenter loop; the headless path stays as-is.
- `src/v2/frontend_sdl.h`, `src/v2/frontend_sdl.cpp`: worker lifecycle, frame
  publishing, input snapshot, split capture/present, and thread ownership
  comments.
- `src/v2/CMakeLists.txt`: SDL thread support is already linked; no new
  dependency.

No core files, no hardware behavior, and no `ps1_docs` change. The worker uses
SDL threads, mutexes, atomics, and a user event; the emulator remains
single-threaded and arena-bound in headless runs.
