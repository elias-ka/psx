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

## Sticky controller request

```text
write DR 01h, run one service pass
STAT          -> 0x0207   (bit 9 set: controller request)
I_STAT bit 7  -> 1
write I_STAT with bit 7 clear, run one pass
STAT bit 9    -> still 1  (request re-raised)
CTRL = 1013h (bit 4), run one pass
STAT bit 9    -> 0
```

## Memory card packet ends

The card model is unchanged by this revision. Read packets end with `47h`, write
packets with `47h`/`4Eh`/`FFh`, and the ID packet with `80h`; those final bytes
do not assert `/ACK`, and the following transfer gets no card response.

## Debug surface

`fields sio0` lists `irq`, `ack`, `rx_pending`, `rx`, and `irq_steps` with live
values. `read 0x1F801044 2` returns `STAT`. The pad/card recipe in
`docs/agent-debugging.md` runs as written.

## Regression

- `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`:
  16/16 passed.
- `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`:
  29 ran, 29 passed.

The `test_sio0_registers` checks were updated for `rx_pending` and the immediate
exchange.

## Rayman boot - open

Full disc boot with this model still reaches the same point as before:

```text
frame ~882:  ChangeClearPAD = 1, sensor counter 0x801CE784 = 1
             VSync: timeout repeats, no disc read after GetID
```

The synchronous pad exchange and the sticky controller request do not change the
IRQ0 behaviour. The game's `VSync` counter is still starved by the kernel
pad/card handler acknowledging IRQ0 before the game's `HookEntryInt` hook runs.
That remains the open blocker tracked by `fix-card-pad-init`.
