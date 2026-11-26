# Verification: complete-sio0-pad-card

Environment: Windows x64, release preset `x64-windows-rel`, genuine PAL
`roms/SCPH-102B.BIN`. Register-level checks drive SIO0 through `psx2_dbg`
while the machine is halted. SIO0 16-bit values are written as little-endian
byte strings, so `0x1003` is written as `0310`.

## Exchange in the service pass

```text
BAUD = 0088h, CTRL = 1003h (TXEN|/CS|ACK interrupt enable)
write DR 01h
read DR         -> FFh   (reply available immediately, no transfer wait)
write DR 42h
read DR         -> 41h   (reply to the address byte)
```

`STAT` after the second write reads `0x0085`: TX ready, TX idle, and `/ACK`.
Reading `STAT` clears the `/ACK` latch; the device state advances only on DR
writes.

## Controller request window

The request is now a 1500-cycle countdown anchored at the DR write. The BIOS
`PAD_init2` probe no longer times out:

```text
breakpoint 0x80004950 (pad-probe timeout) -> 0 hits over a 600M-cycle boot
boot stops at frame 923, PC 0xBFC0918C (card-init scan)
sio0: rx=47h, irq_wait_cycles=0, active=None
```

A longer boot reaches frame 2441, PC `801B7FC8` (game RAM), and the screenshot
`out/evidence/rayman-pad-run3.png` shows Rayman's language-select screen. The
"PLEASE INSERT A STANDARD SONY PLAYSTATION CONTROLLER" screen no longer appears.

## Sticky request mechanics

The request is deferred and sticky once raised:

```text
write DR 01h, run until the request is raised
STAT          -> 0x0207   (bit 9 set: controller request)
I_STAT bit 7  -> 1
write I_STAT with bit 7 clear, run one pass
STAT bit 9    -> still 1  (request re-raised)
CTRL = 1013h (bit 4), run one pass
STAT bit 9    -> 0
```

`test_sio0_registers` also asserts that 1000 cycles leave the request clear,
600 more cycles raise it, and CTRL.4 clears it.

## Memory card packet ends

The card model is unchanged by this revision. Read packets end with `47h`, write
packets with `47h`/`4Eh`/`FFh`, and the ID packet with `80h`; those final bytes
do not assert `/ACK`, and the following transfer gets no card response.

## Debug surface

`fields sio0` lists `irq`, `ack`, `rx_pending`, `rx`, and `irq_wait_cycles` with
live values. `read 0x1F801044 2` returns `STAT`. The pad/card recipe in
`docs/agent-debugging.md` runs as written.

## Regression

- `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`:
  16/16 passed.
- `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`:
  29 ran, 29 passed.

The `test_sio0_registers` checks were updated for `rx_pending` and the immediate
exchange.

## Rayman boot

A full disc boot on `SCPH-102B` reaches the language-select screen at frame
2441 (`801B7FC8`) after the pad probe and card scan. The 320x256 display shows
Rayman's English/Français/Deutsch screen instead of the "insert controller"
message.

`VSync: timeout` still appears and the counter (`0x801CE784`, `0x8914`) still
needs a numeric re-measurement; that is task 5.5 and belongs to the separate
VBlank investigation, not this change.
