# Design

## Context

See `proposal.md` - Why. The current `Sio0` struct (`src/v2/sio0.h`) keeps a
single `transfer_cycles` deadline, a `bool irq` for `STAT` bit 9, and an inline
`pad`/`memory_card` pair per port. `sio0_step()` returns a bool that
`machine.cpp` turns into an immediate `interrupts_raise(7)` on every
acknowledged byte. The device byte machines (`pad_receive`,
`memory_card_receive`) already mirror the documented packet layouts; the
timing, `/ACK`, and interrupt semantics around them do not.

Constraints: no allocation, no exceptions, plain structs and free functions;
the device work runs inside the machine's per-batch service path, so everything
must stay branch-light and allocation-free.

## Goals / Non-Goals

**Goals:**

- One model of a byte that matches the firmware's sequence: byte completes,
  then `/ACK`, then the enabled interrupt, with `STAT` readable in between.
- `I_STAT` bit 7 raised only for enabled `/ACK` edges, and `STAT` bit 9
  covering ACK, RX, and TX conditions.
- Memory card packets end without an `/ACK` on the final byte.
- Observable state for the new deadlines so `psx2_dbg` can show a stuck scan.

**Non-Goals:**

- No change to the pad button protocol, host sampling, or memory card image
  format.
- No BIOS-side emulation: `ChangeClearPAD`, the kernel handler chain, and
  `HookEntryInt` stay guest code.
- No analog/DualShock, multitap, lightgun, or PocketStation support.

## Decisions

**Two deadlines instead of one.** Replace the single `transfer_cycles` with an
explicit phase: `Sio0Phase::Transfer` with `transfer_cycles = BAUD * 8`, then
`Sio0Phase::Ack` with `ack_cycles = 450` for a controller or `170` for a
memory card. Alternative: one deadline with `/ACK` set at completion. Rejected
because the firmware polls `STAT` between writing the byte and the ACK, and a
simultaneous byte/`/ACK` makes the "device present" check pass or fail by
accident rather than by protocol. The ACK numbers come from the reference
emulators' measurements (JaCzekanski's measurements as used by DuckStation);
`ps1_docs` does not fix them, so they stay named constants.

**Interrupt request as a small source set.** Keep `irq_line` (the shared
`STAT` bit 9 request) plus per-source pending flags (`ack_irq`, `rx_irq`,
`tx_irq`). CTRL bit 12 gates `ack_irq`; CTRL bits 10/11 gate TX/RX. A single
`irq_edge` flag is set when `irq_line` goes 0->1 and consumed by the machine,
which raises `I_STAT` bit 7. Alternative: let `machine.cpp` diff the line each
step. Rejected: it adds a shadow copy of device state in the machine and makes
the edge dependent on service granularity. `I_STAT` acknowledgement stays the
guest's job, so a cleared bit is not re-requested for the same byte.

**Zero BAUD is legal.** `transfer_cycles = BAUD * 8`, so an unprogrammed BAUD
completes on the next service pass. Alternative: clamp to a minimum. Rejected
because the doc's reset state is zero and the firmware programs `88h` before
the first transfer; clamping would invent a timing the hardware does not have.

**Device latching per packet.** Keep the existing `active` device field and
reset it only on a `/CS` or port change, which matches "the addressed device
stays selected until it stops asserting `/ACK`". The pad is offered the address
byte before the card on the same port, as today and as the reference does.

**Card final byte.** Each packet's last byte is sent with `ack = false`:
`47h` for read, the write end byte, and `80h` for ID. An unsupported command
replies with the flag byte and `ack = false`. This is a device-table change,
not a new state machine.

**Debug fields.** Add `sio0.phase`, `sio0.transfer_cycles`, `sio0.ack_cycles`,
`irq_line`, and the per-source pending flags to the debug schema so the trace
commands can explain a stalled scan without a breakpoint.

## Risks / Trade-offs

- **ACK constants are empirical** -> keep them as named constants next to a
  comment; if a BIOS revision behaves differently, tune the constant rather
  than special-casing a game.
- **Removing the unconditional IRQ7 can regress a driver that never sets bit
  12** -> `STAT` bit 9 and `I_STAT` bit 7 remain observable independently; the
  BIOS pad/card drivers set the DSR/ACK enable, and the PeterLemon/BIOs runs are
  the regression gate.
- **Zero-BAUD transfers complete immediately** -> acceptable for a reset port;
  the firmware always programs BAUD first.
- **Per-byte phase checks add a branch in the SIO0 step path** -> the step path
  is already only entered while a transfer is active; no new work on idle.
- **Timing is still coarse** -> this is a high-level emulator; the model targets
  protocol ordering, not cycle accuracy.

## Migration Plan

No persisted state or file format changes. Land the timing/ACK change and the
card final-byte change as separate commits so either can be reverted alone.
Rollback is a normal revert; the previous single-deadline model needs no data
migration.
