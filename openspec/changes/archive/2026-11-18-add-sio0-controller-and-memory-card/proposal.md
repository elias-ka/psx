# Proposal

## Why

The BIOS probes both controller ports every VBlank through SIO0 (`PadAutoPolling`),
but the v2 machine routes `0x1F801040..0x1F80105F` into the generic `io_regs`
byte array. No device ever asserts `/ACK`, so every probe times out and the
emulator reports an empty console: no controller input and no memory card.
Programs boot, but they cannot be played or save.

ps1_docs references:

- `ps1_docs/sio/serialinterfacessio.md` (registers, ACK/DSR, reset, widths)
- `ps1_docs/sio/controllersandmemorycards/controller-and-memory-card-overview.md`
- `ps1_docs/sio/controllersandmemorycards/controllers-communication-sequence.md`
- `ps1_docs/sio/controllersandmemorycards/controllers-standard-digital-analog-controllers.md`
- `ps1_docs/sio/controllersandmemorycards/memory-card-read-write-commands.md`
- `ps1_docs/sio/controllersandmemorycards/memory-card-data-format.md`
- `ps1_docs/kernelbios/joypad-functions.md` (InitPAD2/StartPAD2 buffers)

## What Changes

- Add an SIO0 register block at `0x1F801040..0x1F80105F`: DR, STAT, MODE,
  CTRL, BAUD, with the documented on-die partial-write lane behavior.
- Add a byte transfer engine that completes a transfer after a fixed emulated
  delay, latches the device response into RX, raises the `/ACK` level, and
  raises sticky `STAT.9` plus interrupt source 7 (controller).
- Model port selection through `CTRL` bit 13 and reset the addressed device's
  packet state when `/CS` deasserts (`CTRL` bit 1), so each poll starts clean.
- Model a digital controller (address `01`, command `42`) in slot 1. Its button
  halfword comes from a host input callback supplied when the machine is
  constructed.
- Model a formatted 128 KiB memory card (address `81`) in slot 1, supporting
  the `R`, `W`, and `S` commands used by the BIOS card manager and games.
- Leave slot 2 empty so the firmware's no-ACK timeout path remains exercised.
- Add a keyboard-to-button mapping in the SDL frontend.

Explicitly out of scope:

- SIO1, multitap, analog controllers, DualShock configuration/rumble, mice,
  lightguns, PocketStation.
- Memory card files on disk (`.mcr` load/save), card formatting UI, and card
  write-protection.
- Bit-exact baud timing, TX/RX FIFO overflow, parity/framing errors, and the
  documented ~31000-cycle extra delay on memory cards.

## Capabilities

### New Capabilities

- `emulator/sio0`: serial port register block, deferred byte transfers,
  `/ACK`/interrupt reporting, port selection, and the digital controller
  protocol with host-provided button state.
- `emulator/memory-card`: the 128 KiB memory card model, its formatted
  directory layout, and the read/write/ID command protocol.

### Modified Capabilities

- None. The interrupt controller requirements are already source-agnostic, so
  adding source 7 does not change their behavior contract.

## Impact

- New code: `src/v2/sio0.h`, `src/v2/sio0.cpp`, `src/v2/memory_card.h`,
  `src/v2/memory_card.cpp`, `src/v2/pad.h`.
- Modified code: `src/v2/machine.h`, `src/v2/machine.cpp`,
  `src/v2/interrupts.h`, `src/v2/main.cpp`, `src/v2/frontend_sdl.h`,
  `src/v2/frontend_sdl.cpp`, `src/v2/CMakeLists.txt`.
- Test runners pass no host input; their machines see a pad with all buttons
  released, which keeps existing CPU/GPU runs unchanged.
- Validation is observable: the BIOS shell shows a controller and a formatted
  card in slot 1, and the shell can be navigated from the keyboard.
