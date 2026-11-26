# Reference observations: Rayman boot

Same `roms/SCPH-102B.BIN` and Rayman (Europe) `.cue` as the change's other
traces. A separate reference emulator was used only to separate guest behavior
from emulator defects; the hardware docs remain the authority.

## psx2 full disc boot

```text
frame  880  ChangeClearPAD = 1, counter = 1
frame 1344  counter = 2
frame 2678  counter = 6, last_data_lba = 0x4846 (disc reads continue)
VRAM        game graphics and "PLEASE INSERT A STANDARD SONY PLAYSTATION
            CONTROLLER INTO PORT 1" are drawn
display     320x256 is enabled; the screenshot shows that message
```

Forcing `0x8914 = 0` makes the counter run at full speed and render quickly, but
it is not required for progress.

## Sideload: the pad probe

Sideloaded `SLES_000.49` (BIOS shell skipped, pad probe unchanged):

```text
0x4584  DR <- 01h                        cycle 182468588
0x45A4  CTRL <- 3013h (CTRL.4 ACK)       182468987  (+399)
0x45A8  I_STAT <- FFFFFF7Fh              182468988
0x45B0  STAT -> 0007h (RX ready)
0x45D8  DR -> FFh (Hi-Z reply)
0x45E4  waits I_STAT bit 7; 0x4614 reads 0x1 (VBlank only)
0x4950  timeout: reply FFh, return FFFFh
```

The pad never receives `42h`; the ID is not read and `PadInit` fails.

## Cross-check

- **No pad.** The reference keeps the kernel auto-ack enabled (`0x8914 = 1`),
  repeats the pad-driver banner, and its game counter `0x801CE784` crawls (7 by
  frame 2375) while printing `VSync: timeout`. It still renders.
- **Pad attached.** The same reference reaches and renders Rayman's
  language-select screen.
- **Reading.** A failed pad probe does not by itself prevent rendering; the
  counter crawl and `VSync: timeout` are separate from the pad-probe timing.

## Corrected reading

- **No IRQ0/HookEntryInt exception is needed.** The auto-ack is also set in the
  reference, and the game advances with it. The counter crawls; it does not
  freeze.
- **The pad probe misses IRQ7.** The request is raised ~20 cycles after the
  reply and cleared by the kernel's stale acknowledge at ~400 cycles;
  `PAD_init2` times out at `0x4950` and returns `FFFFh`. The docs put IRQ7 at
  ~1500 cycles after the byte.
- The 320x256 scanout is not black. It shows the game's message; the earlier
  "black" capture was taken with `GP1(03h)` display off.

## Next step

- Apply the SIO0 controller request window in `complete-sio0-pad-card`
  section 3 (~1500 cycles, sticky until CTRL.4).
- Verify `PAD_init2` sends `42h`, reads `41h`/`5Ah`, and the game stops retrying.
- Re-measure the VSync counter and `0x8914` after the pad is detected before
  resuming `fix-vblank-event-dispatch`.
- No game shim and no direct write to `0x8914`.
