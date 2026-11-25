# Proposal

## Why

SIO0 currently models only the happy path: one fixed transfer delay, `/ACK`
asserted together with the byte, and interrupt source 7 raised for every
acknowledged byte. The firmware's own pad and card drivers depend on the
documented split between byte completion, `/ACK`, and the ACK interrupt, so a
BIOS card scan can stall before it ever sends the card address `81h`; Rayman on
a genuine PAL BIOS stops in exactly that scan. Make the device model follow the
documented timing so the real BIOS drivers work unmodified.

## What Changes

- Byte timing: derive the transfer delay from `BAUD` (eight bit times) instead
  of a fixed cycle constant.
- `/ACK` split from byte completion: assert it after the documented device
  delay (controller versus memory card), keep it in `STAT` bit 7, and clear that
  input latch on a `STAT` read.
- Interrupt source 7: raise it at the `/ACK` edge only when `CTRL` bit 12 (ACK
  interrupt enable) is set; `CTRL` bit 4 lowers the request. `I_STAT` stays the
  guest's to acknowledge.
- `STAT` bit 9: report the shared SIO0 interrupt request from the RX and TX
  interrupt enables as well as the ACK request.
- Device latching: keep the addressed device selected for the rest of the
  packet until it releases `/ACK`; a `/CS` edge resets both devices on the
  selected port.
- Memory card: answer an unsupported command with the flag byte and no `/ACK`,
  and end every packet without an `/ACK` on its final byte.
- Debug state: expose the transfer deadline, the ACK deadline, and the
  interrupt request so the JSON trace commands can show them.
- **Out of scope**: analog and DualShock modes, multitap, lightguns,
  PocketStation, mouse and keyboard protocols, the BIOS kernel's
  `ChangeClearPAD`/event machinery, and game-specific timing patches.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/sio0`: transfer delay follows `BAUD`; `/ACK` and the ACK interrupt
  are separate from byte completion; interrupt source 7 is gated by the ACK
  interrupt enable; `STAT` bit 7 and bit 9 get their documented semantics.
- `emulator/memory-card`: an unsupported command replies with the flag byte and
  no `/ACK`, and each packet's final byte does not assert `/ACK`.

## Impact

- `src/v2/` subsystem: `sio0.cpp`/`sio0.h` (transfer and ACK scheduling, IRQ7
  gating, `STAT`), `memory_card.cpp`/`memory_card.h` (command fallback, packet
  end), `machine.cpp` (IRQ7 delivered from the ACK line), and the debug state
  schema for the new fields.
- Validation: BIOS and disc boots (Rayman PAL is the end-to-end gate), the
  existing ROM suites, and `ctest`. `psx2_test` stays library-only.
- Hardware references: `ps1_docs/sio/serialinterfacessio.md`,
  `ps1_docs/sio/controllersandmemorycards/controller-and-memory-card-overview.md`,
  `ps1_docs/sio/controllersandmemorycards/controllers-communication-sequence.md`,
  `ps1_docs/sio/controllersandmemorycards/memory-card-read-write-commands.md`,
  `ps1_docs/system/interrupts.md`.
