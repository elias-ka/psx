# Status: resumed - SIO0 pad poll is healthy, card scan never starts

Tasks 1.1-1.3 remain complete. The PAL BIOS work in
`2026-11-25-fix-pal-bios-boot` removed the region hypothesis: `SCPH5502.BIN` in
`roms/` is a known-bad dump, so the earlier traces used the NTSC BIOS and the
PAL/NTSC mismatch theory is void. The re-run below uses the genuine PAL
`SCPH-102B.BIN` with Rayman's own executable.

## Evidence

### The `0x45C4` SIO0 poll is normal

The SIO0 device ring (`trace device --region sio --limit 64`) fills with reads of
`offset 0x4` (`STAT`) at PC `0x45C4`, value `0x0001`. That looked like a stall but
is the normal receive wait:

```text
0x45B0 lhu  $t2, 4($s1)      ; STAT
0x45B8 andi $t3, $t2, 2      ; RX FIFO not empty?
0x45C4 lhu  $t4, 4($s1)      ; spin until bit 1
0x45CC andi $t5, $t4, 2
0x45D0 beq  $t5, $zero, 0x45C4
```

At the breakpoint `CTRL=0x1003`, `transfer_active=1`, `transfer_cycles=0x441`,
`pending_byte=0x01`. The bit appears after the 1089-cycle transfer, so this loop
completes and is not the hang.

### The card scan still never starts

- `0xA001B9D0..0xA001B9FF` is still all zero.
- SIO0 traffic is pad address `01h` only; `81h` is never sent, so
  `port[0].card.phase` stays 0 and `card.flag` keeps its initial `08h`.
- A controlled `81h` poll still proves the model: `STAT=0x0287`, phase 1,
  `/ACK` high, FLAG `08h`, IRQ7 requested.

### The real freeze is the entry-int hook

With `SCPH-102B` + `SLES_000.49`:

- IRQ0 keeps arriving once per frame (`I_STAT=0x1`, `I_MASK=0xD`, one
  `0x80000080` entry per frame).
- Rayman's own IRQ dispatcher `0x801B78F0` calls its callback `0x801B7654` once,
  bumping `0x801CE784` 0 -> 1, and is not reached again.
- After `PadInit` prints `PS-X Control PAD Driver Ver 3.0`, the low-RAM pad/card
  handler `0x4A1C` is the entry-int consumer that acknowledges IRQ0.

`0x4A1C` clearing IRQ0 without chaining is why the game's `VSync` counter
freezes and its wrapper logs `VSync: timeout`.

## Next step

Trace the `0x4A1C` path and the `HookEntryInt` chain:

- Break at `0x4A1C` and `0x80000080` and record which entry-int hook is installed
  before and after `PadInit`.
- Check whether `0x4A1C` is expected to chain to the previous hook, and whether
  the displaced hook pointer is preserved anywhere the BIOS restores from.
- If `0x4A1C` is the kernel's own chained handler, the missing chain is an
  emulator/device-behaviour question; if it is a pad-driver hook that legitimately
  replaces the game's, the card/pad init still has to be fixed first so the pad
  driver takes its normal path.

Do not patch `0xA001B9xx`, force a card poll, or add a game shim.
