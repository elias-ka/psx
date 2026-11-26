# Design

## Context

See `proposal.md` - Why. Relevant evidence from `fix-vblank-event-dispatch`:

- `0x18BC` (VBlank wrapper) and `0x1B44` (`DeliverEvent`) run, but the BIOS
  VBlank handler at `0x8005A5BC` is not reached.
- The EvCB table at `0xA000E028` contains `F4000001` and `F0000011` card events
  only; `F2000003` (VBlank) is absent.
- `OpenEvent` is called for `F4000001` and `F0000011`, not `F2000003`.
- The guest waits in `0xBFC09144..0xBFC091B0` scanning
  `0xA001B9D0..0xA001B9EF`, which stay zero.
- The SIO0 pad byte exchange completes (`STAT=0x0287`, pad phase 1, `/ACK`),
  but the controller request arrives too early: the kernel's stale-IRQ
  acknowledge clears it and `PAD_init2` times out at `0x4950` with `FFFFh`.
  That timing defect is tracked in `complete-sio0-pad-card` section 3; this
  change resumes after the pad probe detects the controller.

The card events and the status table originally pointed at BIOS card
initialization. The later `PAD_init2` trace shows the card scan is downstream:
the pad probe times the controller request out before the card scan starts. The
memory card model and SIO0 card protocol remain register-level verified; the
card-init work resumes once `PadInit` succeeds.

## Goals / Non-Goals

**Goals:**

- Identify whether the stall is `InitCARD2`, `StartCARD2`, `_bu_init`, or a
  lower-level card helper, and which status word never changes.
- Make a formatted card initialize and an empty slot report absence without
  blocking the BIOS init.
- Preserve the SIO0 acknowledge fix and all existing card/controller protocol
  behavior.
- Add bounded trace evidence for the init loop and card-address path.

**Non-Goals:**

- VBlank event dispatch (`fix-vblank-event-dispatch`).
- Writing BIOS status words or adding a Rayman special case.
- Fixing the SCPH5502 boot failure or GPU timing.
- Rewriting the memory card filesystem or directory format.

## Decisions

### Identify the init routine before changing the card

Break at `0xBFC09144`/`0xBFC09188`, read `ra` and the arguments, and map the
caller to the BIOS `InitCARD2`/`StartCARD2`/`_bu_init` entries. Read the
`0xA001B9D0..0xA001B9EF` table after each step to see which word the loop
expects and who should write it.

Alternative: patch the status words directly. Rejected - it hides the guest
handshake and is a BIOS data patch, which the project forbids.

### Trace the card address before changing SIO0

Capture the SIO0 writes and status reads for address `81h` on port 1 and port 2,
including the `/ACK`/IRQ7 sequence. Compare the inserted card (`port[0]`) with
the empty slot (`port[1]`). Do not change `SIO0_TRANSFER_CYCLES` unless the trace
shows the card protocol misses its window; the 500-cycle experiment did not fix
the init loop and was reverted.

### Prefer a card/SIO0 fix over a BIOS shim

The real BIOS runs the init. If the trace proves the guest expects an empty-slot
event that the hardware does not provide, implement the missing hardware
behavior; do not write BIOS memory or special-case Rayman. If the behavior is
guest-only, record the compatibility limitation and pause for a scope decision.

### No new allocation

Any trace uses the existing bounded ring in `DebugServer`; the card model stays
in the `Machine` arena.

### The controller request window is 1500 cycles

The old five-step/three-step request landed about 20 cycles after the byte, so
the kernel's stale acknowledge at ~400 cycles cleared it and nothing re-raised
it. `sio0` now counts `SIO0_TRANSFER_CYCLES` (1500) from each acknowledged byte
and raises the request when the countdown reaches zero. `CTRL.4` clears only a
request that is already raised; it does not cancel a pending countdown. This is
the fix the status note pointed at and matches `complete-sio0-pad-card` section
3. Verified by the Rayman pad probe (`0x80004950` never hit) and the language
select screen.

## Risks / Trade-offs

- **The loop is pad init, not card init** -> The caller trace and status-writer
  trace decide this before touching the card model.
- **Empty-slot timing is BIOS-specific** -> Model the documented no-`/ACK`
  behavior and let the BIOS timeout; do not invent a fake card.
- **A card fix regresses formatted-card reads/writes** -> Keep the existing
  directory/read/write tests and rerun the suite.
- **The VBlank change is paused** -> Resume it only after this change reaches
  VBlank setup; do not mix the two fixes.

## Open Questions

The exact init routine and missing status writer are resolved by the first
trace tasks. If they show guest/BIOS behavior rather than an emulator defect,
surface that before expanding scope.
