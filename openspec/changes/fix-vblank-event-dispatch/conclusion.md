# Conclusion: VBlank event is guest-owned

The resumed trace shows that the missing `F2000003` event is not an emulator
dispatch failure:

- `0x18BC` (VBlank wrapper) and `0x1B44` (`DeliverEvent`) run.
- `0x1B44` scans the EvCB table at `0xA000E028`; only `F4000001` and `F0000011`
  card events are open.
- `OpenEvent` (B(08), `0x1D8C`) is called only for those card events; the game
  never calls `OpenEvent(F2000003, 2)`.
- The pad/card VBlank callback `0x4A1C` runs 88 times in the same window and
  clears IRQ0. That is the game's actual VBlank consumer.
- `0x5000` (the card driver callback reached from `0x4A1C`) runs but does not
  start a card poll; the card status table at `0xA001B9D0..B9EF` stays zero.
- The kernel VSync counter at `0x80079D9C` stays zero because no `F2000003`
  handler was registered. The game does not use that counter.

Conclusion: the VBlank request is delivered and acknowledged by the guest's
PadCardIrq path. The missing `F2000003` handler is the game's choice, not an
emulator defect. Forcing the BIOS VBlank handler or writing the counter would be
a BIOS shim, which this change forbids.

No emulator code change is justified by this trace. The remaining blocker is the
card-change/status handshake tracked in `fix-card-pad-init`, not VBlank
dispatch.
