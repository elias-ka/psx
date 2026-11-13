# Proposal

## Why

The BIOS shell configures Timer1 for the hblank clock (`MODE=0x148`: `EXTC=1`,
`ZRET`, `REPT`) and waits on its counter. The timer subsystem only counts the
system clock, so Timer1 stays at 0 and the SCE intro's palette and wordmark
phases are mistimed: the wordmark is drawn after the gold recolor instead of
while the blue ramp is current. Games that time work on hblank need the source
too.

## What Changes

- Add external clock sources to the timer subsystem: Timer1's hblank signal and
  Timer0's dotclock, selected by `EXTC`.
- Expose the GPU scanline/hblank advance to the timer step, so Timer1 advances
  once per hblank and Timer0 advances from the dotclock ratio.
- Keep the system-clock and Timer2 `/8` paths unchanged.
- Verify Timer1 with `MODE=0x148` advances and the timer probe and full test
  suite still pass. The intro wordmark remains gold: the shell's command
  dispatcher recolors the palette before drawing, recorded as a known
  BIOS shell/CD-menu limitation.

## Capabilities

### New Capabilities

<!-- None. -->

### Modified Capabilities

- `emulator/timers`: the clocking requirement gains the Timer1 hblank and
  Timer0 dotclock sources.

## Impact

- `src/v2/timers.h`, `timers.cpp`: external clock accumulation per channel.
- `src/v2/gpu.h`, `gpu.cpp`: expose per-scanline hblank progress.
- `src/v2/machine.cpp`: pass the hblank ticks into the timer step and order the
  step after the GPU advance.
- `openspec/specs/emulator/timers/spec.md` gains the updated requirement.

References: `ps1_docs/system/timers.md` for `MODE`/`EXTC` and the root counters,
`ps1_docs/gpu/timings.md` for the line and dotclock rates.
