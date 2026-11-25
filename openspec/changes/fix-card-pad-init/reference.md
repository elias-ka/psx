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
```

but it then **renders Rayman's language-select screen** (ENGLISH / FRANÇAIS /
DEUTSCH), with CD and GPU active.

## Controlled experiment in psx2

With the boot frozen after `PadInit`, writing 0 to the `ChangeClearPAD` flag at
`0x8914` unblocks everything:

```text
frame 1183 -> write 0x8914 = 0
counter 0x801CE784: 1 -> 44 -> 89 -> ... -> 347
last_data_lba: 0xFFFFFFFF -> 0xE09      (the game starts loading from disc)
display mode: 640x478 -> 320x256
screenshot: the Rayman "unauthorised reproduction / PIRACY" screen renders
```

The repeated `PS-X Control PAD Driver Ver 3.0` banners stop as soon as the
counter advances, so `PadInit` is retrying on a VSync wait:

- `PadInit` runs at frame ~881; `StartPAD2` sets `0x8914` to 1 and the counter
  stops at 1.
- Each retry prints the banner again while IRQ0 is auto-acknowledged.
- With auto-ack cleared, `PadInit` completes once, the game reads from disc, and
  its first frame is drawn.

## Reading

The blocker is confirmed to be IRQ0 starvation by the kernel pad/card auto-ack,
and the game renders once it is absent. The remaining unknown is why the same
guest sequence does not deadlock in psxe: psxe's pad model is far simpler
(synchronous RX reads, ACK IRQ 512 cycles after the address byte, memory cards
disabled), so either its `PadInit` never reaches `StartPAD2`, or its VSync wait
succeeds before the auto-ack matters.

## Next step

- Trace the game's first `PadInit` VSync wait in psx2: which function waits, and
  whether `StartPAD2` runs before or after the wait. That decides whether the
  driver must complete without VSync (device timing) or whether the auto-ack
  interaction needs a policy decision.
- No game shim and no direct write to `0x8914` belong in the emulator.
