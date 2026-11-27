# Proposal

## Why

Opening the debug listener changed the emulator's speed even when nothing was
attached. `session_run` forced the precise single-step path whenever a server
existed, and `debug_server_should_step` performed a socket `accept()` on every
instruction. Booting a disc with `--debug-json` dropped from ~70 to ~14
fields/s, which makes the workflow it exists for — attach to a hang that only
appears after several minutes of play — impractical.

## What Changes

- A listener with no client costs one socket poll per field and leaves the
  scheduled block path in charge, so emulation speed and the frames produced are
  the same as a run without the server.
- The precise path and the per-instruction hooks engage only while a client is
  attached. Attaching still halts the machine before the next step.
- No protocol change and no change to what a client sees once attached.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `platform/debug-server`: adds a requirement that an attached-but-idle listener
  does not change emulation speed or output, and that the precise path begins
  with the first client.

## Impact

- `src/platform/session.cpp` — the run loop samples attachment per iteration.
- Debugging a hang now starts at full speed and only slows at the moment of
  attach, which is when the slowdown is useful.
- `--precise` keeps its existing meaning and is unaffected.
