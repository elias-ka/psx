# Design

## Context

See `proposal.md` - Why. This revision keeps the synchronous exchange from the
previous revision and fixes the part the BIOS pad probe actually depends on: the
controller request timing. An earlier two-phase model (transfer deadline, then
`/ACK`) had a ~1.5k-cycle transfer delay, but register verification showed the
card drivers did not need the split, so the model was simplified to the
service-pass exchange. That simplification also replaced the request timing with
a five-pass counter. A Rayman `PAD_init2` probe on `roms/SCPH-102B.BIN` now shows
the counter is too early:

- `0x4584` writes DR `01h` at cycle 182468588.
- `0x45A4` writes CTRL `3013h` (`CTRL.4`) at 182468987, 399 cycles later.
- `0x45A8` writes `I_STAT = FFFFFF7Fh` to acknowledge the stale IRQ7.
- The kernel waits for `I_STAT` bit 7 at `0x45E4`/`0x4614`; it reads `0x1`
  (VBlank only) and times out at `0x4950`, stores `FFh` as the reply, and
  returns `FFFFh`.
- With the five-pass request the transfer's IRQ7 was raised after about 20
  cycles, cleared by the `CTRL.4` write, and never re-raised. The pad never
  receives `42h`, so the ID is not read and `PadInit` fails.

The hardware docs say IRQ7 arrives circa 1500 cycles after a byte
(`ps1_docs/sio/controllersandmemorycards/memory-card-read-write-commands.md`),
which is after the measured 399-cycle acknowledge.

## Goals / Non-Goals

**Goals:**

- One exchange per DR write with the reply immediately readable.
- `/ACK` as a latch in STAT bit 7, cleared by a status read or by the
  controller request.
- A controller request raised only after a controller transfer window
  (`SIO0_TRANSFER_CYCLES`, about 1500 cycles), so the firmware's stale-IRQ
  acknowledge at ~400 cycles cannot cancel it, and sticky until CTRL.4.
- Card packets still end without `/ACK`.

**Non-Goals:**

- No per-bit or FIFO-depth modelling, and no BAUD-derived transfer timing.
- No change to the pad button protocol or card image format.
- No BIOS-side emulation.

## Decisions

**Exchange in the service pass.** `sio0_write(DR)` selects the device on `01h`
or `81h`, copies the device's pending reply into the receive latch, and advances
the device state machine in the same call. Alternative: keep a byte transfer
deadline. Rejected: the reply is observable early either way for a driver that
reads DR after RX-ready; the timing the firmware depends on is the controller
request, which is deferred separately.

**Controller request window.** A reply with `/ACK` starts a cycle countdown
(`SIO0_TRANSFER_CYCLES`, about 1500 cycles) anchored at the DR write. The request
is raised only when the countdown elapses; it then stays asserted, re-raising on
every service pass, until CTRL.4 or a port reset. The countdown must be longer
than the kernel's stale-IRQ acknowledge (measured 399 cycles after the byte) and
short enough for the kernel's request wait, which starts at about 1150 cycles
and was still polling at 1780 cycles. 1500 follows the docs.
Alternative: keep the five-pass/three-pass step counter.
Rejected: the request was raised before the kernel's acknowledge and cleared by
it. Alternative: delay the reply byte and `/ACK` as well. Rejected for now: it
adds a pending-reply state without changing what the BIOS probe observes.

**`/ACK` is a latch, not a level.** The device reply sets the latch; reading
STAT clears it, and the controller request also clears it. Alternative: live
level from the device. Rejected: the devices model `/ACK` per reply, and a live
level would stay asserted past the packet's last byte.

**Packet framing on `/CS`.** Writing CTRL with `/CS` released resets the
addressed devices, so the next byte is an address. This replaces the old
edge-based packet reset.

**Debug fields.** `sio0.irq`, `ack`, `rx_pending`, `rx`, and the request
countdown (`irq_wait_cycles`) are the observable state. The countdown replaces
`irq_steps`; the old phase/deadline fields stay gone.

## Risks / Trade-offs

- **A request that is too early is swallowed by the kernel's stale
  acknowledge.** The window must stay above the measured ~400-cycle
  acknowledge; 1500 matches the docs.
- **A request that is too late misses the firmware wait window.** The pad wait
  starts ~1150 cycles after the byte and was still polling at +1780; 1500 lands
  inside it. Re-measure if the kernel loop changes.
- **The sticky request can re-enter the exception handler until CTRL.4 is
  written.** That is the intended contract; a driver that never acknowledges
  keeps the request, which is visible in the trace.
- **BAUD is stored but not used for timing.** A driver that depends on the
  programmed window sees the reply earlier; no observed driver does.
- **No cycle accuracy.** This remains a high-level device model.
