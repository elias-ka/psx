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

## Controller request timing - open

The five-pass request does not satisfy the BIOS acknowledge sequence. Rayman's
`PAD_init2` probe (sideloaded `SLES_000.49`, port 1) shows:

```text
0x4584  DR <- 01h                        cycle 182468588
0x45A4  CTRL <- 3013h (CTRL.4 ACK)       182468987  (+399)
0x45A8  I_STAT <- FFFFFF7Fh              182468988
0x45B0  STAT -> 0007h (RX ready)
0x45D8  DR -> FFh (Hi-Z reply)
0x45E4  waits I_STAT bit 7; 0x4614 reads 0x1 (VBlank only)
0x4950  timeout: reply FFh, return FFFFh
```

At the stop: `sio0.irq=0`, `ack=0`, pad phase 1, `I_STAT=0x1`,
`STAT=0x0500`. The pad never receives `42h`, so the ID is not read and
`PadInit` fails.

The request was raised five service passes (~20 cycles) after the reply and
cleared by the kernel's stale acknowledge. The hardware docs put IRQ7 at
~1500 cycles after the byte. Section 3 of `tasks.md` covers the request window;
this section is replaced with the passing trace when it lands.

## Sticky request mechanics

The request is sticky once raised:

```text
write DR 01h, run until the request is raised
STAT          -> 0x0207   (bit 9 set: controller request)
I_STAT bit 7  -> 1
write I_STAT with bit 7 clear, run one pass
STAT bit 9    -> still 1  (request re-raised)
CTRL = 1013h (bit 4), run one pass
STAT bit 9    -> 0
```

The mechanics are correct; only the five-pass timing is wrong (see above).

## Memory card packet ends

The card model is unchanged by this revision. Read packets end with `47h`, write
packets with `47h`/`4Eh`/`FFh`, and the ID packet with `80h`; those final bytes
do not assert `/ACK`, and the following transfer gets no card response.

## Debug surface

`fields sio0` lists `irq`, `ack`, `rx_pending`, `rx`, and `irq_steps` with live
values. `read 0x1F801044 2` returns `STAT`. The pad/card recipe in
`docs/agent-debugging.md` runs as written. When the request window lands,
`irq_wait_cycles` replaces `irq_steps`.

## Regression

- `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`:
  16/16 passed.
- `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`:
  29 ran, 29 passed.

The `test_sio0_registers` checks were updated for `rx_pending` and the immediate
exchange.

## Rayman boot - open

A full disc boot on `SCPH-102B` reaches frame 1978 with the game counter
`0x801CE784` at 5 and the 320x256 display showing "PLEASE INSERT A STANDARD SONY
PLAYSTATION CONTROLLER INTO PORT 1". The scanout is not black; the earlier
capture was taken with `GP1(03h)` display off.

The boot is gated by the pad probe above, not by IRQ0 starvation. The game's
VBlank callback runs and the counter crawls rather than freezing. After the
request window lands and `PAD_init2` detects the pad, re-measure the counter and
`0x8914` before resuming `fix-vblank-event-dispatch`.
