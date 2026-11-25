# Reference run: psxe

Reference emulator: `github.com/allkern/psxe` (cloned to a temp folder, not
installed). A small headless harness links its core, runs the same
`roms/SCPH-102B.BIN` and Rayman cue, and reads guest RAM directly.

## Result

psxe has the kernel auto-ack enabled (`0x8914 = 1`) and its game counter
`0x801CE784` **crawls** (7 by frame 2375) while it prints `VSync: timeout` and
repeats the pad-driver banner. It still reaches and renders Rayman's content.

## Controlled experiment in psx2

The current synchronous SIO0 model behaves the same way:

```text
frame  880  ChangeClearPAD = 1, counter = 1
frame 1344  counter = 2
frame 2678  counter = 6, last_data_lba = 0x4846 (disc reads continue)
VRAM        game graphics and "PLEASE INSERT A STANDARD SONY PLAYSTATION
            CONTROLLER INTO PORT 1" are drawn
display     320x256 is enabled; the scanout is black
```

Forcing `0x8914 = 0` makes the counter run at full speed and render quickly, but
it is not required for progress.

## Corrected reading

- **No IRQ0/HookEntryInt exception is needed.** The auto-ack is also set in the
  working reference, and the game advances with it. The earlier "double-ack
  deadlock" conclusion was wrong: the counter crawls, it does not stay frozen.
- Remaining device-side gaps seen in the drawing: the BIOS pad driver is not
  detecting the controller (the game asks for one), and the 320x256 scanout is
  black even though VRAM holds the game's frame.

## Next step

- Pad detection: run the BIOS `PAD_init2` probe against the synchronous SIO0
  model and fix the response that fails detection.
- Scanout: check the display-area base after the game's mode switch; VRAM has
  the image, so this is a GPU display-area issue rather than a drawing issue.
- No game shim and no direct write to `0x8914`.
