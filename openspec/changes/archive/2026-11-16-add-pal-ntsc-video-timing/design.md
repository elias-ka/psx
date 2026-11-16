# Design

## Context

See `proposal.md` - Why. The GPU already owns the scanline/field clock:
`Gpu::scanline`, `field_lines`, `long_field`, and `line_accumulator` in
`src/v2/gpu.h`. `gpu_step` converts CPU cycles into line periods, and
`gpu_advance_scanline` wraps the field, sets `frame_ready`, and advances the
hblank count that feeds Timer1. All of that is parameterized by two hardcoded
NTSC constants.

The frontend presents once per `frame_ready` and relies on renderer vsync
(`src/v2/frontend_sdl.cpp`), so the emulated field duration never reaches the
host clock. The machine and test runners drive the same `machine_step` loop
without any pacing.

Hardware references:

- `ps1_docs/gpu/timings.md` - video clocks, line counts, refresh rates.
- `ps1_docs/gpu/display-control-commands-gp1.md` - `GP1(08)` NPB, `GP1(06/07)`.
- `ps1_docs/gpu/status-register.md` - field length and interlace behavior.

## Goals / Non-Goals

**Goals:**

- Select line period and field length from `GP1(08)` bit 3 (NPB).
- Make PAL `Y2` values in `0x125`-`0x133` produce VBlank and IRQ0.
- Keep Timer1 hblank correct by deriving it from the same scanline clock.
- Pace interactive presentation to the duration of the completed field.

**Non-Goals:**

- Modeling the console crystal separately from the video mode.
- Timer0 dotclock rate, GPUSTAT bit 13/31 refinements, reset phase alignment.
- PAL auto-centering or weaving interlace fields for display.

## Decisions

### Derive timing from the video mode, not a console setting

Use NPB to pick a two-entry table. The matched-console assumption gives:

| Mode | Video cycles/line | CPU cycles/line | Half-cycles | Field (240p / 480i) |
| --- | ---: | ---: | ---: | --- |
| NTSC | 3412.5 | 2152.5 | 4305 | 263 / 263-262 |
| PAL | 3405 | 2167.5 | 4335 | 314 / 313-312 |

CPU clock is 33.8688 MHz for both consoles; only the video clock and the mode
change. The exact PAL value is 2167.59 CPU cycles, rounded to 4335 half-cycles;
over a 314-line field that is about 14 CPU cycles, well below the 3-cycle
instruction granularity.

Alternative considered: add a `--region` option and model all four
console/mode combinations. Rejected for this change because the mismatch is
under 1% and no current asset can exercise it. It can be added later by turning
the table into `[region][mode]` without changing the clock plumbing.

### Apply line period immediately and field length at the wrap

`gpu_step` reads the current mode for each line period. `field_lines` is
recomputed in `gpu_advance_scanline` only when the field wraps, which is how the
interlace path already works.

This keeps a mid-field `PAL -> NTSC` write safe: the old 314-line field runs to
its normal end, then the next field is 263 lines. A `NTSC -> PAL` write simply
produces a shorter first PAL field. The existing "next scanline or field
boundary" requirement covers the one-field transition.

Alternative considered: latch a pending mode and apply both values at the wrap.
It is more state for the same observable behavior at field granularity.

### Keep `GP1(00)` selecting NTSC timing

The hardware reset installs 256x240 NTSC mode, so `gpu_clear_state` continues to
set 263 lines and the NTSC line period regardless of the mode a game selected
before the reset. A PAL game re-selects PAL with `GP1(08)` after reset.

### PAL works through the existing VBlank code

`gpu_in_vblank` is already written as `Y2` through `Y1` with wrap and an
out-of-range guard. Once `field_lines` is 314, `Y2=0x133` is inside the field and
IRQ0 is raised at the normal edge. No special-case PAL branch is needed.

### Track the completed field duration in `Gpu`

Add two `u32` members to `Gpu`:

```text
field_half_cycles       accumulated while the current field scans
last_field_half_cycles  snapshot taken when the field wraps
```

`gpu_advance_scanline` adds the active line period to `field_half_cycles`, and
on wrap copies it to `last_field_half_cycles`, resets it, and sets
`frame_ready`. Because the accumulation uses the line period of each line, a
field that changes mode halfway still reports its real duration.

Expose `u64 gpu_field_duration_ns(Gpu const*)`:

```text
last_field_half_cycles * 1_000_000_000 / (2 * 33_868_800)
```

This is a pure read; it does not mutate the GPU.

All new state is plain integer fields inside `Gpu`, which `machine_create`
already allocates with `push_struct` in the persistent arena. No new
allocation, no pointers, and no lifetime change.

### Pace in the frontend, not in `machine_step`

Keep `SDL_SetRenderVSync(1)`. Add a frontend-side wait around present:

```text
u64 start = SDL_GetTicksNS();   // before running the field
... run one field ...
frontend_present();
frontend_pace(start + gpu_field_duration_ns(gpu));
```

`frontend_pace` reads `SDL_GetTicksNS()` and sleeps only while it is before the
deadline, using `SDL_DelayPrecise` when available and `SDL_DelayNS` otherwise.
The anchor is taken before the field runs so emulation and presentation both
count toward the field duration instead of being added on top of it.

If present already took longer than the deadline, the function returns
immediately; the next frame starts from a fresh `start` and the loop never
accumulates a sleep debt.

Alternative considered: disable vsync and sleep exactly to the field duration.
Rejected because it would trade PAL speed accuracy for tearing. Vsync plus a
short delay keeps the average rate correct and the image stable.

Alternative considered: pace inside `machine_step`. Rejected because headless
runs and the CPU/GPU test runners must remain deterministic and fast; pacing is
an interactive frontend concern.

### Leave Timer1 untouched

Timer1 already counts GPU hblank deltas. PAL fields emit 314 events per field
instead of 263, so the timer follows automatically.

## Risks / Trade-offs

- **Matched-console error** -> mixed-region content is off by under 1% in line
  period and refresh. Accepted for high-level emulation; the table can grow a
  region axis later.
- **One mixed field on a mode switch** -> a write that changes NPB mid-field
  leaves the current field at its old length. This matches the documented
  next-boundary behavior and is invisible in normal games, which set the mode
  once at startup.
- **Vsync quantization** -> on a 60 Hz display a 49.8 Hz field is shown on
  refresh boundaries with roughly 3.4 ms of sleep. Average speed is correct,
  but 50 Hz content judders slightly against 60 Hz. Accepted without audio to
  sync to.
- **50 Hz-only display** -> NTSC content cannot present faster than the panel.
  Inherent to vsync-based presentation; not a regression.
- **Host slower than real-time** -> when emulation itself exceeds the field
  duration, pacing adds no delay and the field rate becomes host-bound. The
  deadline logic can cap speed, not create it; it was verified with a temporary
  faster step multiplier on a host that runs psx2 below real-time.
- **Timer0 dotclock remains approximate** -> unchanged by this change and still
  recorded as a known limitation from the hblank work.
- **No PAL test asset** -> validation needs a PAL PS-EXE supplied locally.
  NTSC regression plus a real PAL game or a small psn00bsdk probe is the
  acceptance path.

## Migration Plan

No data migration. All new state is in-memory emulator state owned by the
machine. Rollback is restoring the single NTSC constants and removing the
frontend pace call; no spec or save-format change is involved.

## Open Questions

None blocking. Whether to add a `--region` setting and whether a PAL test
binary will be supplied are deferred to validation and can be answered without
changing this design.
