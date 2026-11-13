# Proposal

## Why

Timer1 at `0x1F801110` always reads zero. The BIOS shell's wait loop spins on
that counter, so the SCE intro's phases are mistimed and the wordmark is drawn
after the palette has turned gold instead of while it is dark blue. The v2
machine has no timer subsystem at all, so any ROM that counts time or uses a
timer interrupt cannot work either.

## Status

The timers are implemented and verified, but Timer1 alone does not restore the
dark-blue wordmark: the shell still recolors the palette gold before drawing and
holds that phase. The intro color is split into a separate follow-up
(`investigate-sce-logo-phase-trigger`); the timer subsystem is a valid
standalone addition.

## What Changes

- Add three 16-bit timers at `0x1F801100 + 0x10*N` with `COUNT`, `MODE`, and
  `COMP` registers.
- Count from the system clock, with Timer2's `/8` prescaler.
- Implement target compare, overflow, `ZRET` reset, `EQUF`/`OVFF` flags,
  `CMP`/`OVFL` interrupts (sources 4/5/6), one-shot/repeat, and pulse/toggle.
- Reset the counter and IRQ state on a `MODE` write, and clear the timer state
  on machine reset.
- Wire the timer block into the machine I/O region and advance it from
  `machine_step`.

Timer0's dotclock and Timer1's hblank clock sources (`EXTC=1`) are deferred to a
follow-up; the shell uses the system clock, and no current ROM needs them.

## Capabilities

### New Capabilities

- `emulator/timers`: the three root counters, their registers, clocking,
  compare/overflow behavior, flags, and interrupt requests.

### Modified Capabilities

<!-- None. -->

## Impact

- `src/v2/timers.h`, `src/v2/timers.cpp`: new timer state and register logic.
- `src/v2/machine.h`, `machine.cpp`: own the timer state, route the I/O block,
  and advance the counters per step.
- `src/v2/interrupts.h`: timer interrupt source IDs 4-6.
- `src/v2/CMakeLists.txt`: build the new module.
- `ps1_docs/system/timers.md` is the reference.

No new dependencies; all state lives in the persistent machine arena.
