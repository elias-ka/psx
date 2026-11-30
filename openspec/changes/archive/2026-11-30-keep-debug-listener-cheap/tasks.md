# Tasks

## 1. Session loop

- [x] 1.1 Stop deriving the run path from the listener's existence; sample client attachment per iteration (`src/platform/session.cpp`)
- [x] 1.2 Poll the listener once per field while nothing is attached, so a connection is still noticed
- [x] 1.3 Gate the per-step debug hooks on attachment instead of on the server existing

## 2. Verification

- [x] 2.1 Measure an idle listener against a plain run: 89.8 vs 95.6 fields/s (14 before the fix)
- [x] 2.2 Confirm the field-6000 pixel-tag dump with an idle listener is byte-identical to a plain run
- [x] 2.3 Exercise attach, step, detach, and reattach against a live disc boot
- [x] 2.4 `ctest -R psx`: 18/18 pass
- [x] 2.5 Record the attach-latency and between-commands trade-offs in `design.md`
- [x] 2.6 Replace the blocking idle poll with `debug_server_poll_idle`: 19 -> 75.3 fields/s after an attach and disconnect, with the frame buffer still byte-identical
- [x] 2.7 Keep `--debug-wait`'s startup halt: only a halt left by a client that attached is cleared

## Follow-ups (separate changes)

- Reproduce the SOTN black-screen hang now that attaching is cheap; if it needs
  full-speed determinism, add a pad script so the CLI can drive the intro skip.
