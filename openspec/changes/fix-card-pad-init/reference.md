# Reference run: psxe

Reference emulator: `github.com/allkern/psxe` (cloned to a temp folder, not
installed). A small headless harness links its core, runs the same
`roms/SCPH-102B.BIN` and Rayman cue, and reads guest RAM directly.

## Result

psxe's no-pad headless harness has the kernel auto-ack enabled (`0x8914 = 1`)
and its game counter `0x801CE784` **crawls** (7 by frame 2375) while it prints
`VSync: timeout` and repeats the pad-driver banner, because `PadInit` fails with
no controller attached. The psxe app, with a digital pad attached, reaches and
renders Rayman's language-select screen.

## Controlled experiment in psx2

The current synchronous SIO0 model with a pad present still fails `PadInit`
because the controller request is raised too early (see `status.md`). It behaves
like psxe's no-pad harness:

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

## Corrected reading

- **No IRQ0/HookEntryInt exception is needed.** The auto-ack is also set in the
  working reference, and the game advances with it. The earlier "double-ack
  deadlock" conclusion was wrong: the counter crawls, it does not stay frozen.
- **The pad probe misses IRQ7.** The controller request is raised ~20 cycles
  after the reply and cleared by the kernel's stale-IRQ acknowledge at ~400
  cycles; `PAD_init2` times out at `0x4950` and returns `FFFFh`. psxe schedules
  the request at 512 cycles; the docs say ~1500.
- The 320x256 scanout is **not** black. It shows the game's message; the earlier
  "black" capture was taken with `GP1(03h)` display off.

## Next step

- Apply the SIO0 controller request window in `complete-sio0-pad-card`
  section 3 (~1500 cycles, sticky until CTRL.4).
- Verify `PAD_init2` sends `42h`, reads `41h`/`5Ah`, and the game stops retrying.
- Re-measure the VSync counter and `0x8914` after the pad is detected before
  resuming `fix-vblank-event-dispatch`.
- No game shim and no direct write to `0x8914`.
