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
and the game renders once it is absent. The exact sequence in psx2:

- frame 231: the game calls `ChangeClearPAD(0)` (`ra=0x800689C4`).
- frame ~881: `PAD_init2` (`0x609C`) prints the banner, calls `StartPAD2`
  (`0x4B90`) on its valid-type path, and returns 2. `StartPAD2` calls
  `ChangeClearPAD(1)`, so `0x8914` becomes 1.
- The game's counter `0x801CE784` advances once (0 -> 1) and freezes; its next
  VSync wait times out forever.
- `PAD_init2` never restores the flag and the game has no second
  `ChangeClearPAD(0)` call.

## Next step

- The remaining question is a policy one: the kernel's pad/card VBlank handler
  acknowledges IRQ0 (by design, when `ChangeClearPAD` is on) before the game's
  `HookEntryInt` hook runs, which starves the hook. Fixing it means either a
  documented exception in the guest-side kernel behavior, outside the project's
  "no BIOS internals" rule, or accepting that such games stay blocked.
- No game shim and no direct write to `0x8914` belong in the emulator.
