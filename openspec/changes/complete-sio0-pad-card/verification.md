# Verification: complete-sio0-pad-card

Environment: Windows x64, release preset `x64-windows-rel`, genuine PAL
`roms/SCPH-102B.BIN`. Register-level checks drive SIO0 through `psx2_dbg`
while the machine is halted at the BIOS entry. SIO0 16-bit values below are
written as little-endian byte strings, so `0x1003` is written as `0310`.

## Byte timing and the ACK split (1.1-1.4)

```text
BAUD = 0088h, CTRL = 1003h (TXEN|CS|ACK interrupt enable)
write DR 01h
```

- 500 cycles: `STAT` bit 1 (RX ready) clear, `/ACK` clear.
- 1200 cycles (past 0x88 * 8 = 1088): RX ready set, `/ACK` still clear.
- 1700 cycles (past the 450-cycle controller ACK delay): `/ACK` set,
  `STAT` bit 9 set, `I_STAT` bit 7 set.
- Reading DR returns `FFh` for the address byte; the next transfer returns
  `41h`.
- Writing the next DR releases `/ACK` immediately (`STAT` bit 7 clear) until
  that transfer's own ACK delay elapses (`1.4`).

## Interrupt request model (2.1-2.4)

- CTRL bit 12 clear (`0003h`): `/ACK` asserts but `I_STAT` bit 7 stays clear.
- CTRL bit 12 set: `I_STAT` bit 7 sets once per acknowledged byte.
- Clearing `I_STAT` bit 7 after the edge does not re-raise it for the same
  byte; a later byte raises it again.
- RX interrupt enable (bit 11): `STAT` bit 9 and `I_STAT` bit 7 set at byte
  completion, before `/ACK`.
- TX interrupt enable (bit 10): `STAT` bit 9 sets on the DR write.
- CTRL.4 clears `STAT` bit 9 without touching the latched `I_STAT` bit, which
  stays the guest's to clear.
- CTRL.6 returns MODE/CTRL/BAUD to zero and clears the request.

## Memory card packet ends (3.1-3.4)

- Read of sector 0: the packet ends with `47h` after 135 transfers; that
  transfer has `/ACK` clear and the next transfer gets `FFh` with no response.
- Write of sector 0: `5Ch`, `5Dh`, then the end byte `47h` with `/ACK` clear.
- ID command: replies `5A 5D 5C 5D 04 00 00 80`; the first seven transfers
  assert `/ACK`, the `80h` transfer does not.
- Unsupported command `11h`: the command byte is acknowledged, the reply is the
  flag byte `08h`, and that transfer does not assert `/ACK`.

## Debug surface (4.1, 4.2)

`fields sio0` lists `phase`, `transfer_cycles`, `ack_cycles`, `irq_line`,
`ack_irq`, `rx_irq`, `tx_irq`, and `irq_edge` with live values. The pad/card
recipe in `docs/agent-debugging.md` runs as written; `read 0x1F801044 2`
returns `STAT`.

## Regression (5.1, 5.2)

- `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`:
  16/16 passed.
- `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`:
  29 ran, 29 passed.

The `test_sio0_registers` checks were updated for the phase field, and the
cdrom pickup test for the disc-present extra (from the other change).

## Rayman boot (5.3) - blocked

Full disc boot reaches the game:

```text
disc boot: BIOS shell
System ROM Version 4.5 05/25/00 E
ResetCallback: _96_remove ..
```

Frames advance past 1100, VRAM changes through the Sony Computer Entertainment
logo, and the boot log never stalls in the BIOS card status loop. But the log
then repeats `VSync: timeout`, `0xA001B9D0` stays zero, and no `81h` card poll
appears, so the game's own first frame is still not reached.

The byte-level model now matches the reference, so the remaining stall is not
in SIO0 register/ACK behavior. It is the guest pad/card driver path: the game's
`PadInit` runs, the BIOS `StartPAD2`/`StartCARD2` turn on `ChangeClearPAD`
auto-ack, and the kernel acknowledges IRQ0 before the game's `HookEntryInt`
hook. This is the same path tracked by `fix-card-pad-init`; the card scan never
starts, so the game never restores its own IRQ0 handling.

`trace device --region sio` showed no entries at that point because the shared
trace ring had been overwritten by other regions, so the card poll could not be
sampled that way. A breakpoint on the card engine (`0x4498`) is the next step if
this path is revisited.
