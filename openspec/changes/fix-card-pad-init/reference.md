# Reference run: psxe

Reference emulator: `github.com/allkern/psxe` (cloned to a temp folder, not
installed), prebuilt Windows binary, same `roms/SCPH-102B.BIN` and the same
Rayman (Europe) `.cue`.

```text
psxe -a -b roms/SCPH-102B.BIN -L 3 "<Rayman cue>"
```

## Result

psxe prints the same message storm as psx2:

```text
PS-X Control PAD Driver  Ver 3.0
VSync: timeout
VSync: timeout
...
```

but it then **renders Rayman's language-select screen** (ENGLISH / FRANÇAIS /
DEUTSCH) in its window, with the CD and GPU still active.

## What this means

- The `VSync: timeout` message is not the boot blocker for this game. psxe
  reaches the game's content while logging the same timeouts, so a frozen raw
  IRQ0 callback alone does not stop the game.
- The card/pad device layer is not the difference: psxe's pad model is much
  simpler (synchronous RX reads, ACK IRQ scheduled 512 cycles after the address
  byte), yet the guest reaches the same point.
- psx2 reaches the same TTY lines (PadInit banner, then timeouts) but never
  loads anything after the controller `GetID` command: the last CD commands in
  the psx2 trace are `Test(20)`, `Nop`, and `GetID`, then silence. The game is
  running in its VSync wrapper loop (`0x801B7A..`/`0x801B7F..`) without
  issuing the next disc read or display setup.

## Next step

Compare what happens after `PadInit` on both sides, in this order:

1. Does psx2's `PadInit` return to the game? Sample the return address stack or
   break at the instruction after the game's call.
2. Does the game issue a CD command after `GetID` in psxe (it must, to load the
   language screen)? Compare with psx2's `--trace-cd` log, which stops at
   `GetID`.
3. Only then decide whether the difference is a device response (what the game
   waits on) or the VSync counter itself.

The prebuilt screenshot is
`%TEMP%\opencode\sio0-verify\psxe2.png` for this session; it is not committed.
