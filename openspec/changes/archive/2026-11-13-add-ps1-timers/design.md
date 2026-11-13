# Design

## Context

See `proposal.md` - Why. The current machine routes `0x1F801000..0x1F801FFF`
through `machine_io_read/write` into a raw byte array, so the timer block at
`0x1F801100` is storage, not a counter. The BIOS shell's wait loop reads
`0x1F801110` and spins on a value that never changes.

`ps1_docs/system/timers.md` defines the register layout and modes.

## Goals / Non-Goals

Goals:

- Make the three counters count, compare, overflow, and raise sources 4/5/6 at
  the documented points.
- Give the shell a working Timer1 so its phase waits resolve.
- Keep the implementation data-oriented and arena-owned.

Non-Goals:

- Timer0 dotclock and Timer1 hblank clock sources (`EXTC=1`). They are deferred
  and documented; the shell uses the system clock.
- The documented 1-2 cycle stalls after mode/counter writes and wraps. They are
  a few cycles against periods in the thousands and do not affect the intro;
  record them as a known limitation.
- Cycle-exact timer/CPU phase relationships.

## Decisions

### One timer tick per machine step

`machine_step` advances each timer by `MACHINE_CPU_CYCLES_PER_STEP` (three
cycles), the same cycle estimate the GPU clock uses. Timer2's `/8` prescaler
keeps a cycle remainder in the channel. This is enough for the shell's
millisecond waits and avoids a second clock domain.

Alternative considered: derive timer cycles from the GPU scanline clock.
Rejected because the CPU step estimate already drives the rest of the machine
and the shell only needs monotonic time.

### Counters advance one tick at a time

A step advances at most a few cycles, so each tick can increment the counter and
check compare/overflow directly. This keeps `ZRET`, `EQUF`/`OVFF`, and the IRQ
conditions in one place and avoids skip logic for a target crossed mid-step.

Alternative considered: add the whole step and test ranges. Rejected because it
complicates the compare/overflow ordering for little gain at three cycles per
step.

### Mode writes reset the channel

Writing `MODE` stores the mode bits, resets `COUNT` to zero, clears
`EQUF`/`OVFF`, and clears the one-shot state, matching the documented reset.
Writing `COUNT`/`COMP` only changes those registers.

### IRQ lines are edge-raised into I_STAT

Each channel keeps a one-step pulse line (pulse mode) or follows the `INTF`
toggle transition (toggle mode). `machine_step` compares the line mask before
and after advancing the timers and raises the timer source on zero-to-one only.
Deasserting a line does not clear `I_STAT`, matching the interrupt controller's
latch semantics.

### Deferred external clock sources

`EXTC=1` on Timer0/Timer1 selects dotclock/hblank. Those clocks are not
available in the high-level machine, so the channel does not count in that mode.
The limitation is recorded in the proposal and can be revisited when a ROM
depends on it.

## Risks / Trade-offs

- **Games using hblank/dotclock timers** -> they see a stopped counter; record
  the limitation and add GPU-clock sources when a concrete ROM needs them.
- **Ignored 1-2 cycle stalls** -> sub-cycle period differences; not observable
  in the intro or current tests.
- **One-shot/toggle semantics are easy to get wrong** -> cover them with a
  temporary PS-EXE probe and the mode-flag readback.
- **Timer IRQs could preempt the shell unexpectedly** -> raise only on the
  line's rising edge and leave the I_STAT latch to software.

## Timer Implementation Result

The timer module is implemented and verified with a temporary probe (22 checks
pass): register readback, free-run counting, Timer2 `/8`, target reset,
overflow, flags clearing on mode read, one-shot/repeat, toggle mode, and the
machine `I_STAT` source 5.

The intro result does **not** meet task 3.2's color check:

```text
with timers     blue ramp 4.5..7.4 s   gold ramp from 7.4 s   first wordmark 9.3 s
                the shell then holds the gold phase for >17 s
```

Timer1 now counts, but the shell still recolors the wordmark palettes gold
before drawing and never returns to the blue phase. The remaining blocker is the
shell's phase trigger (kernel/CD activity), not the counter. Per the stop rule,
the timer subsystem stands on its own; the intro color is split into a separate
follow-up investigation.

## Migration Plan

No data migration. Timer state is added to `Machine` and zeroed by machine reset.
Roll back by restoring the raw I/O block and removing the timer step.

## Open Questions

None blocking; the deferred clock sources and cycle stalls are recorded
limitations.
