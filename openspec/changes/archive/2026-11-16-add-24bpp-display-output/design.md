# Design

## Context

See `proposal.md` - Why. The display path is already split into a GPU helper
and a frontend consumer:

- `gpu_display_area` derives the active rectangle and reports `bpp24` from
  `GP1(08)` bit 4.
- `gpu_display_pixel` converts one pixel to `0xAARRGGBB`, currently returning
  black for `bpp24`.
- `frontend_present` builds the texture through `gpu_display_pixel` and prints a
  one-time 24bpp warning.
- The GPU test harness has its own `derive_image`, which reads VRAM as 15bpp
  directly and ignores the display mode.

Hardware references:

- `ps1_docs/gpu/video-memory-vram.md` - 24bpp byte layout.
- `ps1_docs/gpu/display-control-commands-gp1.md` - `GP1(08)` LBS and the rule
  that drawing commands always write 15bpp.
- `ps1_docs/gpu/status-register.md` - GPUSTAT bit 21 mirrors LBS.

## Goals / Non-Goals

**Goals:**

- Decode the 24bpp VRAM stream in the shared scanout helper.
- Make the frontend and the golden-image harness consume the same decode.
- Validate with the existing PeterLemon `MemoryTransfer24BPP` asset.

**Non-Goals:**

- 24bpp drawing commands, MDEC decode, or 24bpp `GP0(C0)` readback.
- 2MB VRAM and 480i field weaving.
- Modeling the extra 24bpp display timing cost.
- Changing 15bpp output or the GPU drawing path.

## Decisions

### Decode three bytes per pixel from the display start halfword

The documented layout is three consecutive bytes per pixel, R/G/B, with two
pixels per three halfwords. For display pixel `p` relative to the start
halfword:

```text
byte   = 3 * p
half   = start_x + byte / 2
lane   = byte % 2
lo     = vram[row][half]
hi     = vram[row][(half + 1) & 1023]
rgb    = (lo | (hi << 16)) >> (lane * 8)
red    = rgb & 0xFF
green  = (rgb >> 8) & 0xFF
blue   = (rgb >> 16) & 0xFF
```

The `& 1023` on each halfword keeps the existing row-wrap behavior and lets a
pixel straddle VRAM X=1023 into X=0. The first pixel always begins on the low
byte of the display start halfword, which maps the PeterLemon upload at
halfword 240 to display pixel 160 and matches its reference.

Alternative considered: treat 24bpp as 32-bit pixels with a padding byte.
Rejected because the hardware packs 6 bytes per two pixels, so the padding
model would shift every second pixel.

### Share the decode with the golden-image harness

`derive_image` will build a `GpuDisplayArea` from the GPU's display origin and
color depth, then call `gpu_display_pixel` for each reference-sized pixel with
`enabled = true`. Existing 15bpp output is byte-identical because both paths
already expand the same 5-bit fields.

Alternative considered: add a 24bpp branch inside `derive_image`. Rejected
because two decoders would drift, and the production path is what the test
should exercise.

The harness still derives `reference_width x reference_height` from the origin,
as it does today; the reference crop is unchanged.

### Keep color-depth state where it is

No new members. `GpuDisplayArea.bpp24` already carries the mode from
`gpu_display_area`, and `display_mode` holds the register value. `gpu_display_pixel`
takes the area it is given, so the frontend and harness share the same input
without touching machine or arena lifetimes.

### Remove the frontend fallback

The warning and `warned_24bpp` field are deleted. The frontend already calls
`gpu_display_pixel`, so no other presentation change is needed.

### Validate with MemoryTransfer24BPP

Add the existing test to `roms/tests/gpu_tests.txt` with `exact` comparison.
Its reference contains only `(0,0,0)`, `(255,255,255)`, and `(255,0,0)`, so no
gamma transform is involved. The test selects 320x240 24bpp, uploads bytes with
`GP0(A0)`, and copies them with a VRAM-to-VRAM copy, covering both the display
stream and the halfword copy path.

## Risks / Trade-offs

- **Odd display-start alignment is unverified** -> the implementation starts at
  the low byte of the start halfword, matching the documented stream and the
  test's even starts. Record it as an accuracy assumption; a real odd-start
  capture can refine it later.
- **The test also exercises VRAM-to-VRAM copy** -> the current 15bpp
  interpretation already shows the sprites, so the copy path is probably fine.
  If the test still fails after scanout, investigate the copy separately rather
  than folding it into the display decode.
- **`derive_vram_image` changes meaning in 24bpp mode** -> it will show the full
  VRAM as a 24bpp stream when that mode is active. It is a diagnostic dump, so
  this is acceptable.
- **24bpp timing cost is not modeled** -> `drawing-timings.md` notes extra
  display cost; timing accuracy is outside this change.
- **MDEC remains absent** -> real 24bpp FMV still cannot be produced, but direct
  `GP0(A0)` uploads (including the test) now display correctly.

## Migration Plan

No data migration and no new state. Rollback restores the black fallback, the
frontend warning, the 15bpp-only harness derive, and removes the manifest entry.

## Open Questions

None blocking. Whether to support odd display-start alignment and 24bpp MDEC
output can be answered by later captures or a separate change.
