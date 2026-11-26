# Proposal

## Why

SIO0 exchanges a byte with the addressed device in the service pass and raises
controller interrupt source 7 a few service passes later. The BIOS pad driver
acknowledges the stale IRQ7 about 400 cycles after the byte and then waits for
the new request. With the five-pass counter the request has already come and
gone, so `PAD_init2` times out, `PadInit` fails, and Rayman retries it and draws
"PLEASE INSERT A STANDARD SONY PLAYSTATION CONTROLLER INTO PORT 1". The BIOS
card driver uses the same acknowledge-then-wait sequence for every byte.

Make the controller request follow the documented ~1500-cycle transfer window so
the real BIOS drivers work unmodified.

## What Changes

- Byte exchange: keep the service-pass exchange; the reply is readable from DR
  immediately and the device state advances only on DR writes.
- `/ACK`: keep it as a latch in STAT bit 7, cleared by a STAT read or by the
  controller request.
- Controller request: replace the five-pass/three-pass counter with a cycle
  window of `SIO0_TRANSFER_CYCLES` (about 1500 cycles) anchored at the DR write.
  The request is raised only after the window and stays asserted, re-raised on
  every service pass, until `CTRL` bit 4 or a port reset.
- `STAT` bit 9: report the shared SIO0 interrupt request from the request line.
- Device latching: keep the addressed device selected for the rest of the
  packet until it releases `/ACK`; a `/CS` edge resets both devices on the
  selected port.
- Memory card: answer an unsupported command with the flag byte and no `/ACK`,
  and end every packet without an `/ACK` on its final byte.
- Debug state: expose the request countdown (`irq_wait_cycles`) with the other
  SIO0 fields.
- **Out of scope**: analog and DualShock modes, multitap, lightguns,
  PocketStation, mouse and keyboard protocols, the BIOS kernel's
  `ChangeClearPAD`/event machinery, and game-specific timing patches.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/sio0`: the controller request follows a cycle transfer window
  instead of a pass counter; `/ACK` and the reply keep their latch semantics;
  `STAT` bit 7 and bit 9 keep their documented meanings.
- `emulator/memory-card`: an unsupported command replies with the flag byte and
  no `/ACK`, and each packet's final byte does not assert `/ACK`.

## Impact

- `src/v2/`: `sio0.cpp`/`sio0.h` (request countdown and completion),
  `machine.cpp` (IRQ7 delivered from the request line),
  `debug_state_schema.inc` and the debug docs for the countdown field, and the
  SIO0 tests.
- Validation: BIOS and disc boots (Rayman PAL is the end-to-end gate), the
  existing ROM suites, and `ctest`. `psx2_test` stays library-only.
- Hardware references: `ps1_docs/sio/serialinterfacessio.md`,
  `ps1_docs/sio/controllersandmemorycards/controller-and-memory-card-overview.md`,
  `ps1_docs/sio/controllersandmemorycards/controllers-communication-sequence.md`,
  `ps1_docs/sio/controllersandmemorycards/memory-card-read-write-commands.md`,
  `ps1_docs/system/interrupts.md`.
