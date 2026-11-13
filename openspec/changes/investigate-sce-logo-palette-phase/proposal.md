# Proposal

## Why

The SCE boot wordmark renders gold/red instead of dark blue in the v2 window.
Investigation shows the GPU color path is behaving correctly: the wordmark quad
is drawn after the shell overwrites its CLUT with the gold animation ramp. This
change records that finding so the next investigation targets the shell's
palette/phase sequencing instead of the GPU color conversion.

## What Changes

- No code, behavior, or spec change yet. This change captures the investigation
  note and its evidence for a future fix.
- Records the wordmark draw command, its CLUT address, and the palette timeline.
- Records the two remaining hypotheses for the next investigation.

Explicitly out of scope: implementing a fix, adding BIOS/CD/timer emulation, and
changing the GPU color path or its specs.

## Capabilities

### New Capabilities

<!-- None. -->

### Modified Capabilities

<!-- None. This is a note-only capture; skip_specs is set in .openspec.yaml. -->

## Impact

No code or dependency impact. The note is reference material for the next
change that investigates the SCE intro phase.

## Investigation Notes

### Wordmark draw

The `SONY COMPUTER ENTERTAINMENT` wordmark is a **flat textured quad** drawn
from texture page `0xD`:

```text
GP0 2C808080                     color 0x808080
  v0 (200, 68)  uv CLUT=0x780C  u=0    v=0
  v1 (440, 68)  uv tpage=0x000D u=239  v=0
  v2 (200, 92)  uv              u=0    v=47
  v3 (440, 92)  uv              u=239  v=47
```

At draw time the draw area is `0,241..639,480` and the draw offset is `(0,241)`,
so the quad lands at screen `y=309..333`. `CLUT=0x780C` decodes to
`x=(0x0C)*16=192`, `y=0x780C>>6=480`, i.e. the 16-entry palette at VRAM
`(192, 480)`.

Texture page `0xD` is the 240x48 four-bit wordmark atlas.

### Palette timeline

Row 480 is below the 239-line display area and is used as scratch palette /
gradient storage. Polling `(192, 480)` during boot:

```text
t=2.1..2.9s  shell uploads a gradient ramp across row 480 in 16px strips
             (x=0, 64, 128, 192, 256, 320)

t=2.6s       (192,480) = 0x4E51 0x41AB 0x3968 0x3525 0x2480 ...
             -> blue / blue-gray ramp

t=4.1s       (192,480) = 0x0016 0x0015 0x0016 0x0015 0x0036 ...
             -> gold / dark-red ramp

t=5.1s+      wordmark quad drawn every frame, sampling the gold ramp
             -> gold/red text
```

The blue values exist for only ~1.5 s and are overwritten before the wordmark is
drawn.

### Why this is not a GPU color bug

- The values in VRAM are exactly what the shell wrote; the GPU samples the CLUT
  it is given.
- The wordmark's palette at draw time is `0x0016` (r=22, g=0..1, b=0), which is
  the red we render.
- Flat, textured, and Gouraud color paths pass the golden-image tests, and the
  gold diamond renders correctly.

### Remaining hypotheses

1. **Phase/order** - the shell should draw the wordmark while the blue ramp is
   current, but the gold ramp upload lands first. This matches the known
   VSync/kernel/CD wait recorded in the archived
   `investigate-gpu-command-submission` change, where the shell never leaves the
   intro phase.
2. **Palette placement** - the gold ramp should land in a different VRAM slot,
   or the wordmark should use a different CLUT; an addressing/offset difference
   would put the gold values on top of the wordmark palette.

### Next step

Trace what triggers the shell's palette uploads and phase transitions (VBlank
count, timer, or CD event) and compare the ordering with a reference boot. The
GPU color conversion itself is not the target.
