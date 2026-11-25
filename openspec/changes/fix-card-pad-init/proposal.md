# Proposal

## Why

Rayman (Europe) on `SCPH1001.BIN` now gets past the SIO0 acknowledge bug and the
`VSync: timeout` storm, but it still does not reach gameplay. The guest waits in
the BIOS card/pad init loop at `0xBFC09144..0xBFC091B0`, polling
`0xA001B9D0..0xA001B9EF`; those words stay zero.

The game has already opened the card events (`F4000001`, `F0000011`) through
`OpenEvent`, and the SIO0 pad poll completes. The VBlank event (`F2000003`) is
absent from the EvCB table, but that is downstream: the guest never reaches the
code that would open it because the card/pad init status never advances. The
VBlank work is paused in `fix-vblank-event-dispatch`.

This change isolates and fixes the card/pad initialization handshake so the
game can reach its VBlank setup.

## What Changes

- Trace the BIOS card/pad init loop at `0xBFC09144..0xBFC091B0`, its caller, and
  the status words at `0xA001B9D0..0xA001B9EF`.
- Trace the SIO0 card sequence for address `81h` and the empty second slot, and
  inspect the memory-card protocol state and card events.
- Fix the confirmed emulator card/SIO0 behavior so a formatted card initializes
  and an empty slot reports absence without blocking initialization.
- Keep the SIO0 acknowledge fix (`I_STAT` acknowledge must not complete a
  transfer or re-raise IRQ7) and do not write BIOS kernel variables or add a
  game-specific shim.
- Validate that Rayman reaches its VBlank setup and gameplay, then resume
  `fix-vblank-event-dispatch`.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/memory-card`: add that card initialization completes for an inserted
  formatted card and for an empty slot, and that an empty slot does not leave
  the BIOS init waiting indefinitely.

## Impact

- `src/v2/memory_card.cpp` / `src/v2/memory_card.h` if the card protocol or
  empty-slot behavior is wrong.
- `src/v2/sio0.cpp` / `src/v2/machine.cpp` if the card address/ACK path or card
  setup is wrong.
- `src/v2/debug_server.cpp`: bounded trace evidence for the init loop and card
  protocol.
- `psx2_test` and the CPU/PeterLemon/GPU/SPU ROM suites; headless Rayman is the
  end-to-end gate.
- Out of scope: VBlank event dispatch (`fix-vblank-event-dispatch`), the
  SCPH5502 Reserved Instruction / A0(40h) boot failure, GPU timing, LLDB
  behavior, and game-specific boot shims.
