# Design

## Context

See `proposal.md` - Why. `src/v2/cdrom.cpp` already has a visible-cause byte, a
`pending[8]` response queue, a `promote_timer`, a `command_timer`, a `busy`
latch, and a periodic sector timer. Two gaps matter: command responses and
drive-generated causes share one queue with no spacing, and a command written
while `busy` overwrites the latched command and restarts its timer. Parameter
checks are hand-written per command case.

The device runs inside `machine_service_*`, so state stays in the `Cdrom` struct;
no allocation, no exceptions, and no host callbacks beyond the existing disc
reader and CD audio frame source.

## Goals / Non-Goals

**Goals:**

- A command table with parameter counts and pickup classes, so command pickup
  is data, not code.
- A separate drive-cause queue that cannot overtake a command response and is
  spaced from the previous interrupt.
- A deterministic replacement rule when a second command arrives while one is
  latched, without losing queued causes.
- Uniform incorrect-parameter handling through the table.

**Non-Goals:**

- No new commands: the set required by `emulator/cdrom` is already present.
- No change to disc image parsing, sector contents, CD-DA mixing, or the
  host interface layout.
- No cycle-accurate HC05 timing; the model keeps coarse, documented delays.

## Decisions

**Command table.** Add a fixed `CommandInfo` array indexed by command byte with
`name`, `min_params`, `max_params`, and a pickup class. `cdrom_execute` keeps
its per-command bodies; the table supplies validation and the pickup delay.
Alternative: keep the per-case `count != N` checks. Rejected: the checks are
already inconsistent (some commands accept any count), and the spec now makes
parameter handling observable.

**Two queues, one visible cause.** Command responses stay in `pending[]`; drive
causes move to `drive_pending[]`. `cdrom_deliver_response` promotes a command
response whenever one is queued; a drive cause is promoted only when the command
queue is empty, no command is `busy`, and `interrupt_spacing_timer` has expired.
Alternative: keep one FIFO and rely on ordering. Rejected: a sector decoded
during a command pickup would otherwise be delivered as soon as the cause
clears, without spacing, and could be read where the game expects the command
result.

**Pickup classes, not per-command constants.** The table names a pickup class
(`normal`, `init`); the actual cycle count adds an extra when a disc is
mounted. A replacing command inherits the remaining pickup by carrying the
current timer value instead of resetting it.

**Replacement rule.** On a command write while `busy`, compare the new command's
`min_params` with the latched command's. New `min_params` greater than or equal
to the latched one replaces it and keeps the remaining pickup; otherwise the
parameter FIFO is cleared and the latched command stays, so it reports the
incorrect-parameter error. The rule only touches `command`, `param_*`, and the
timers; `pending[]` and `drive_pending[]` are never cleared.

**Spacing constant.** Add `CDROM_INTERRUPT_SPACING` as a named constant next to
the existing `CDROM_PROMOTE_CYCLES`, with a comment that the exact value is
taken from reference emulator measurements, not from `ps1_docs`. Drive causes
start the spacing timer when they are posted.

**Debug fields.** Add `cdrom.command_name`, the remaining pickup, the drive
queue depth, and the spacing timer to the debug schema so a stalled boot shows
which queue is holding the response.

## Risks / Trade-offs

- **Longer pickup with a disc can slow an existing disc boot** -> the base
  constants stay as they are; only the disc-present extra changes, and the
  existing disc-boot tests are the gate.
- **Spacing can delay a sector by a few thousand cycles** -> acceptable at the
  emulator's level of accuracy; the game must still see monotonic positions.
- **Replacement rule is a heuristic drawn from reference emulators** -> it only
  touches a command that has not executed yet; a wrong choice costs a timeout
  in that game, not state corruption.
- **Drive-cause queue could grow if software never clears causes** -> keep a
  small fixed ring and drop the oldest drive cause with a debug log, matching
  the "newest sector wins" rule.
- **Parameter errors become uniform** -> some commands previously accepted any
  count; the spec's error byte `20h` is the observable contract, and disc boot
  exercises the common path.

## Migration Plan

Land in three commits: command table and pickup classes, drive-cause queue and
spacing, then the conformance fixes found by the audit. Each is independently
revertible and none changes persisted state.
