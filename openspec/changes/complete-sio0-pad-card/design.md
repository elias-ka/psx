# Design

## Context

See `proposal.md` - Why. The earlier revision modelled a byte as two deadlines
(transfer, then `/ACK`). Verification showed the BIOS pad/card drivers do not
need that split, and the extra states made the controller harder to reason
about. This revision exchanges the byte in the service pass, as the simplest
model that matches the observed driver behavior, and makes the controller
interrupt a sticky request.

## Goals / Non-Goals

**Goals:**

- One exchange per DR write with the reply immediately readable.
- `/ACK` as a latch in STAT bit 7, cleared by a status read or by the
  controller interrupt.
- A controller interrupt that stays requested until CTRL.4, so an `I_STAT`
  acknowledge does not lose the request.
- Card packets still end without `/ACK`.

**Non-Goals:**

- No baud-rate timing, transfer FIFO depth, or per-bit modelling.
- No change to the pad button protocol or card image format.
- No BIOS-side emulation.

## Decisions

**Exchange in the service pass.** `sio0_write(DR)` selects the device on `01h`
or `81h`, copies the device's pending reply into the receive latch, and advances
the device state machine in the same call. Alternative: keep the transfer
deadline. Rejected: the deferred window added state without changing the
observable protocol, and the drivers do not need it.

**`/ACK` is a latch, not a level.** The device reply sets the latch; reading
STAT clears it, and the controller interrupt also clears it. Alternative: live
level from the device. Rejected: the devices model `/ACK` per reply, and a live
level would stay asserted past the packet's last byte.

**Sticky controller request.** A reply with `/ACK` starts a short step counter
(five passes for a controller, three for a card). When it expires the request is
set, and it stays set, re-raising on every pass, until CTRL.4 or a port reset.
Alternative: one edge per reply gated by the ACK interrupt enable. Rejected:
the request is a device-side condition, and dropping it because `I_STAT` was
acknowledged hides it from a slow handler.

**Packet framing on `/CS`.** Writing CTRL with `/CS` released resets the
addressed devices, so the next byte is an address. This replaces the old
edge-based packet reset.

**Debug fields.** `sio0.irq`, `ack`, `rx_pending`, `rx`, and `irq_steps` are the
observable state; the old phase/deadline fields are gone.

## Risks / Trade-offs

- **A driver that expects `/ACK` to persist across several status reads will
  see it once.** The devices' own state still advances only on DR writes, so a
  driver polling `/ACK` must read it immediately after the write. This matches
  the reference behavior and is verified with the BIOS driver.
- **The sticky request can re-enter the exception handler until CTRL.4 is
  written.** That is the intended contract; a driver that never acknowledges
  keeps the request, which is visible in the trace.
- **BAUD is stored but not used for timing.** A driver that depends on the
  programmed window sees the reply earlier; no observed driver does.
- **No cycle accuracy.** This remains a high-level device model.
