# Design

## Context

See `proposal.md` - Why. The current state relevant to this change:

- `gpu_advance_scanline` sets `field_ready` only on a zero-to-one VBlank
  transition, using `gpu_in_vblank`. `gpu_step` returns that same transition
  so `machine_step` can request IRQ0.
- `gpu_in_vblank` returns false when `Y2 >= field_lines`; the docs and
  `openspec/specs/emulator/gpu/spec.md` require that, so IRQ0 is correctly
  suppressed for `Y1=24`/`Y2=264` on a 263-line field.
- `main.cpp` and `machine_run_frame` present only after `field_ready`. With
  IRQ0 suppressed, that flag never sets and both loops spin.
- 62 of 76 PeterLemon demos set `GP1(07)=0x042018` (24..264) and 4 set
  `0x07E018` (24..504), so the window freezes on 66 of them. Their VRAM output
  is correct and matches the shipped reference PNGs.

## Goals / Non-Goals

Goals:

- Make presentation follow the field clock and stay responsive for any
  `GP1(07)` range, including out-of-range `Y2` and `Y1 == Y2`.
- Keep VBlank IRQ0 generation exactly as it is, including out-of-range
  suppression.
- Keep one frame per field and the same present path for the window and
  `machine_run_frame`.

Non-Goals:

- Host VSync or presentation-timing accuracy.
- Changing the active display rectangle, 24bpp output, or overscan cropping.

## Decisions

### The frame boundary is the field wrap, not VBlank

`gpu_advance_scanline` already detects the wrap from the last line to line 0.
Rename `field_ready` to `frame_ready` and set it on that wrap instead of on
`vblank_started`. `gpu_step`'s return value keeps carrying `vblank_started`
for IRQ0, so presentation and interrupts become independent signals.

This costs one condition in a function that already runs per scanline and
removes the dead "set but never consumed" state that the current gate leaves
when VBlank is suppressed.

Alternative considered: keep `field_ready` and add a second flag. Rejected
because the two flags would always be consumed together, and one of them
would be unused for out-of-range `Y2`.

Alternative considered: clamp `Y2` to `field_lines` inside `gpu_in_vblank`.
Rejected because it makes IRQ0 fire where the hardware suppresses it,
contradicting the documented behavior and the existing requirement, and it
does not fix the `Y1 == Y2` case.

### Present consumers wait on `frame_ready`

`main.cpp` and `machine_run_frame` swap their wait condition from `field_ready`
to `frame_ready` and keep clearing it before presenting. The headless path is
unchanged because it never waits for a frame.

Alternative considered: restore the pre-`877a8bd` fixed cycle budget
(`MACHINE_CPU_CYCLES_PER_FRAME`). Rejected because it drifts from the actual
field clock, can present mid-frame, and has no field-boundary semantics to
reuse for tests.

Alternative considered: drive presentation from a host timer. Rejected
because it duplicates timing, can present a half-updated frame, and ignores
the GPU field state that already exists.

### Presentations coalesce

If the guest advances more than one field before the host presents (slow
host, headless-independent paths), the boolean `frame_ready` already
coalesces them into one present. That matches the old behavior and avoids a
queue that can grow without bound.

## Risks / Trade-offs

- **Present at line 0 vs line `Y2`** -> the image can be one VBlank window
  earlier than before. The active rectangle is unchanged, and the reference
  frames do not depend on when presentation samples them.
- **Reset timing** -> `gpu_clear_state` keeps `frame_ready` false, so a reset
  cannot trigger a present before the first wrap.
- **Interlace** -> both the 263- and 262-line fields wrap, giving one present
  per field. If per-frame alternating fields need different pacing, revisit.
- **Some games use IRQ0 for frame pacing** -> unchanged, because IRQ0 still
  follows `gpu_in_vblank`; only presentation moves.
- **`machine_run_frame` is currently unused** -> update it anyway so the API
  cannot regress into the same hang.

## Migration Plan

No data migration. The GPU remains a function of its register state. Roll back
by setting `frame_ready` on `vblank_started` again and restoring the wait
condition.

## Open Questions

- Whether the frontend should crop TV overscan (8 lines top and bottom) when
  the display area is empty or tall. Deferrable; it does not affect the hang.
