# Design

## Root cause

Two costs stacked when a listener was open with no client:

1. `use_precise = config.precise || debug != nullptr` selected the single-step
   path for the whole run, even though nothing was attached. That alone is
   roughly 1.5x on a game workload.
2. `debug_server_should_step` was called before every step. With no client it
   falls through to `os_socket_accept(listener, 0)` — a syscall per instruction.

Together, boot dropped from ~70 to ~14 fields/s.

## Decision

Split "a listener exists" from "a client is attached":

```
outer loop, once per field:
    if (debug && !debug_server_has_client(debug)) debug_server_poll_idle(debug);

inner loop, per step:
    attached     = debug && debug_server_has_client(debug);
    use_precise  = config.precise || attached;
    if (debug && use_precise) -> debug_server_should_step() before the step
    if (debug && attached)    -> debug_server_after_step() after the step
```

Nothing attached: the scheduled block path runs, and the only server cost is one
non-blocking poll per field. Attached: the precise path and the per-step hooks
engage, which is exactly when they are wanted.

## A halt must not outlive its client

The first version of this polled the listener with `debug_server_should_step`,
which accepts with a 50 ms timeout whenever `halted` is set. `halted` was set on
attach and never cleared when the client went away, so after the first attach
every field paid the timeout: measured 19 fields/s with the process 92% idle,
against 90 without a listener. `debug_server_poll_idle` accepts with a zero
timeout and clears a leftover halt, but only when a client has attached at least
once, so `--debug-wait`'s deliberate startup halt still holds the machine.


## Trade-offs

- **Attach latency.** A client that connects is noticed at the next field
  boundary, so the halt is up to ~16 ms late and lands on a block boundary
  rather than an instruction boundary. For the motivating case — attach to a
  guest that is already stuck — the machine is not advancing anyway, so this
  costs nothing. `--precise` still gives instruction-exact stepping for anyone
  who needs it from the first instruction.
- **The machine runs between `psx_dbg` invocations.** Each invocation opens its
  own connection, and dropping it resumes the run, so a multi-command
  investigation sees a few frames of progress between commands. Harmless for a
  hang; worth remembering when reading two states in a row.

Alternatives rejected:

- *Poll every N instructions instead of every one.* Still forces the precise
  path, so most of the loss remains.
- *Accept in a watcher thread.* Adds a thread and a handoff to save one cheap
  syscall per field.
- *Require `--precise` alongside the listener.* Keeps the trap for anyone who
  forgets, and the whole point is that opening a listener should be free.

## Validation

- Idle listener, 6000 fields: 89.8 fields/s, versus 95.6 for a run with no
  listener and 14 before this change.
- After an attach and disconnect, 6000 fields: 75.3 fields/s (was 19 with the
  blocking poll).
- Field-6000 pixel-tag dump with an idle listener is byte-identical to the
  no-listener run, so the alternate path does not perturb emulation — before and
  after the attach.
- Attach, `step 5`, `detach`, and reattach were exercised against a live disc
  boot: state, step, and resume all behave.
- `ctest -R psx`: 18/18 pass.

