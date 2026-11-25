# Design

## Context

See `proposal.md` - Why. The relevant current state:

- `machine_interrupts_write` treats an `I_STAT` write as a controller operation,
  then, when bit 7 is cleared, calls `sio0_complete_at_ack` and re-raises
  `INTERRUPTS_IRQ_CONTROLLER` if that completes a transfer.
- `sio0_complete_at_ack` bypasses the deferred transfer delay and can raise
  IRQ7 from inside the acknowledge.
- `sio0_step` already owns deferred completion through `transfer_cycles`
  (`SIO0_TRANSFER_CYCLES`, 1500 cycles).
- `ps1_docs/system/interrupts.md` defines `I_STAT` as a status register:
  writing zero clears a source and writing one leaves it unchanged.
  `ps1_docs/sio/controllersandmemorycards/controller-and-memory-card-overview.md`
  defines the SIO0 byte/ACK timing.
- The observed Rayman stall shows repeated IRQ7 requests and a zero BIOS VSync
  counter; the BIOS VBlank handler never runs while the pad/card path clears
  IRQ0.

## Goals / Non-Goals

**Goals:**

- Make `I_STAT` acknowledgement controller-only: no device state change and no
  same-source re-request.
- Make SIO0 transfer completion and IRQ7 edges device-timed through
  `sio0_step`.
- Keep the firmware's received byte and `/ACK` observable inside its existing
  wait window.
- Verify the SIO0 pad poll completes and the controller contract holds; leave
  the separate VBlank event-dispatch failure to `fix-vblank-event-dispatch`.
- Leave the emulator's arena model and data layout unchanged.

**Non-Goals:**

- Fixing VBlank event dispatch or the `VSync: timeout` symptom itself
  (`fix-vblank-event-dispatch`).
- Fixing the SCPH5502 Reserved Instruction / A0(40h) boot failure.
- Changing GPU VBlank timing, event delivery, or the BIOS scheduler.
- Adding a game-specific boot shim or writing BIOS kernel variables.

## Decisions

### Remove the I_STAT-to-SIO0 completion hook

`machine_interrupts_write` will only update `I_STAT`/`I_MASK` and the CPU line.
It will not call into SIO0. This follows the interrupt-controller contract and
removes the IRQ7 re-raise path.

Alternative considered: keep the hook but suppress the re-raise. That leaves an
`I_STAT` write mutating device state, still violates the SIO0 contract, and
keeps two owners of transfer completion.

### Let `sio0_step` own completion

`transfer_cycles` remains the single completion timer. When it expires,
`sio0_complete_transfer` publishes the response, updates `/ACK`, and requests
IRQ7 once for an intermediate byte. A later transfer requests a new edge.

Alternative considered: complete synchronously on the data write. The spec
requires the response not be immediate, and the firmware relies on that gap.

### Tune the delay, not the acknowledge

If removing the hook exposes a firmware race, adjust `SIO0_TRANSFER_CYCLES`
within the documented response window. Do not reintroduce an `I_STAT`
side effect. The existing 1500-cycle value is the starting point; any change
must be justified by the observed BIOS acknowledge time and the `/ACK` timeout.

Alternative considered: a second "stale ack" timer inside SIO0. Only add it if
measurements show a single completion deadline cannot satisfy both the
firmware's ack ordering and its timeout; that would still be SIO0-owned state,
not an interrupt-controller side effect.

### Retire `sio0_complete_at_ack`

The function has no callers after the hook is removed. Delete its declaration
and definition rather than leaving dead behavior. No new allocation or
long-lived state is introduced; `Sio0` remains inside the `Machine` arena and
`transfer_cycles` is already part of it.

### Validate with the existing trace surface

`psx2_dbg` already exposes `trace device --region irq` and `sio`, plus
`state`, `irq`, `fields`, and the BIOS VSync counter can be read with
`read 0x80079D9C 4`. The trace response can exceed the 16 KiB cap, so add a
bounded `--limit N` (and, if cheap, an `--offset` filter) to the trace command
instead of changing the protocol. This is a debug-surface improvement, not a
game shim.

## Risks / Trade-offs

- **Firmware misses the response after its early I_STAT ack** -> Measure the
  BIOS ack and completion times with the trace; tune `SIO0_TRANSFER_CYCLES`
  inside the documented window. If a single deadline is insufficient, add an
  SIO0-owned stale-ack timer as described above.
- **The VBlank timeout has a second cause** -> The trace already shows the
  IRQ7 re-raise and the missing VBlank handler. If removing the hook removes
  the IRQ storm but the BIOS VBlank handler still does not run, stop expanding
  this change and capture a follow-up for VBlank event delivery; do not hide it
  with a BIOS-variable write.
- **IRQ7 becomes edge-lossy** -> `sio0_complete_transfer` requests IRQ7 once per
  intermediate byte; the acknowledge leaves device state unchanged. Verify a
  second byte produces a second request.
- **Performance** -> No new per-instruction work; the existing `sio0_step`
  timer and `I_STAT` write path remain O(1). No allocation.

## Migration Plan

Code-only change in `src/v2`; no saved-state or data migration. Revert by
restoring the `machine_interrupts_write` hook and `sio0_complete_at_ack` if a
firmware regression is found, but do not ship the hook as the final fix.

## Open Questions

None that change the specs or task order. The exact SIO0 delay constant, if it
needs adjustment, is resolved by measurement during the tasks.
