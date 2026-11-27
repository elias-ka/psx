# Proposal

## Why

A sampled profile of Castlevania: Symphony of the Night on the booted BIOS shell
shows the frame split almost evenly between two hot loops that do no useful
emulation work:

```
  rasterizer       ~43%    (33% of it four-texel texture sampling)
  timers           ~27%    (three timer_tick calls per emulated cycle)
  CPU interpreter  ~20%
  everything else  ~10%
```

The title screen ran at 72 fields/s, i.e. 1.2x real time. Both hot loops are
regressions in cost, not accuracy: semi-transparency blending is quantized and
per-primitive, and the timers walk one tick at a time when the hardware only
exposes the resulting counter and flags.

## What Changes

- **Timers advance in one step when no event can occur.** A channel whose
  compare target and overflow point both fall outside the tick window adds the
  whole count to its counter instead of calling `timer_tick` per tick. Channels
  with an event inside the window keep the existing per-tick walk, so counter
  values, `EQUF`/`OVFF`, `INTF`, and the interrupt line are unchanged.
- **Texture filtering is off by default.** `--filter` now defaults to `nearest`,
  matching the texture-sampling requirement in `emulator/gpu`. The four-texel
  path stays available for people who want it, but it is no longer paid for by
  default, and it no longer changes what the emulated GPU produces out of the
  box.
- No emulated-GPU behavior changes. No new dependencies. No API change.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/timers`: adds a requirement that batched advancement is observably
  identical to advancing one tick at a time, and that cost does not scale with
  the tick count when no event falls in the window.
- `emulator/gpu`: adds a requirement that the emulated texture sample reads one
  texel, so any smoothing is a host presentation choice and cannot drift into
  the rasterizer.

## Impact

- `src/emulator/timers.cpp` — batched advancement.
- `src/platform/options.h`, `src/platform/options.cpp` — filter default and help
  text.
- Default picture changes slightly for users who never passed `--filter`
  (nearest instead of a four-tap blur). `--filter bilinear` restores it.
- No effect on the golden-image GPU suite, which already ran with filtering off.
- `ps1_docs/system/timers.md` is the reference for counter, compare, and
  overflow behavior.
