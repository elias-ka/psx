# Status: paused

Tasks 1.1-1.3 are complete. The card/pad init loop is traced, but the root cause
is not yet a confirmed emulator defect.

## Evidence

- The loop at `0xBFC09144..0xBFC091B0` is called from `0xBFC08BAC`; the caller
  is a card directory/status routine.
- `InitCARD2` (`0x5DA8`), `StartCARD2` (`0x4C70`), and `_bu_init`
  (`0xBFC09914`) each run once.
- `0xBFC09144` runs 38 times and `0x5E80` runs 43 times; the status table at
  `0xA001B9D0..0xA001B9EF` stays zero.
- The SIO0 trace in the last 120 entries contains only the pad address `01h`;
  address `81h` is never sent and the memory-card phase stays 0/idle.
- `0x1B44` (`DeliverEvent`) and `0x4A1C` (pad/card VBlank callback) run, but
  the card driver never starts a card poll.
- Shortening `SIO0_TRANSFER_CYCLES` to 500 did not change the status table; it
  was reverted to 1500.

## Conclusion so far

The card model itself is not shown to be wrong: the inserted card is never
addressed. The blocker is the BIOS card-change/status handshake before the first
`81h` poll. It may depend on the VBlank/PadCardIrq event path, or it may be
guest/BIOS behavior that the emulator does not reproduce.

Paused before task 2.1. Do not patch the BIOS status table or add a game shim.
