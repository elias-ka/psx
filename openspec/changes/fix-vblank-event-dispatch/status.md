# Status: paused

Tasks 1.1 and 1.2 are complete. The bounded PC-hit trace and the EvCB/callback
reads are recorded in `tasks.md`.

The change is paused because the immediate blocker is the BIOS card/pad init
loop, not VBlank dispatch:

- `0x18BC` (VBlank wrapper) and `0x1B44` (`DeliverEvent`) run.
- `0x8005A5BC` / `0x8005A5E0` (BIOS VBlank handler/counter) never run.
- The `F2000003` VBlank event is absent from the EvCB table at `0xA000E028`;
  only `F4000001` and `F0000011` card events are open.
- `OpenEvent` is called only for those card events, never for `F2000003`.
- The guest waits in `0xBFC09144..0xBFC091B0` for
  `0xA001B9D0..0xA001B9EF`, which stay zero.

The card/pad init work is captured in `fix-card-pad-init`. Resume this change
after that change reaches VBlank setup.

## Resumed investigation

The resumed trace is recorded in `conclusion.md`: the game never opens
`F2000003`; `0x18BC`/`0x1B44` run, and the pad/card callback `0x4A1C` is the
actual VBlank consumer. The missing BIOS VBlank handler is guest behavior, not
an emulator dispatch failure. No emulator code change is justified without a
BIOS shim. The remaining blocker is the card-change/status handshake in
`fix-card-pad-init`.

