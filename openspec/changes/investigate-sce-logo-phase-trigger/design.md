# Design

## Context

See `proposal.md` - Why and Evidence. Timer1 is implemented and verified, but
the intro still recolors the wordmark palettes gold before drawing them. The
post-timer timeline is:

```text
t=4.5..7.4 s   blue ramp current at (192,480)
t=7.4 s        gold ramp replaces it
t=9.3 s        first wordmark draw (GP0 0x2C, CLUT 0x780C/0x7810/0x7814)
t=9.3..30 s    shell holds the gold phase
```

The timer work is archived in `2026-11-13-add-ps1-timers`; the palette/CLUT
investigation is archived in `2026-11-13-investigate-sce-logo-palette-phase`.
The relevant references are `ps1_docs/system/timers.md` and
`ps1_docs/gpu/display-control-commands-gp1.md`.

## Goals / Non-Goals

Goals:

- Identify what triggers the 7.4 s recolor and the 9.3 s wordmark draw.
- Determine whether the recolor is an intentional animation phase or a missing
  event.
- Decide whether a bounded high-level fix exists, or apply the stop rule.

Non-Goals:

- Implementing the fix in this change.
- BIOS kernel, scheduler, TCB, or CD command/IRQ reimplementation.
- Changing the GPU color path or the timer register semantics.

## Decisions

### Trace the timer wait and the recolor together

The timer now counts, so the shell's `MODE`/`COMP` values and the wait target
are observable. Correlate the Timer1 registers, the palette upload, and the
wordmark draw in one trace. This distinguishes "the wait completed at the wrong
time" from "the wait completed correctly and the shell intentionally recolors".

Alternative considered: disassemble the shell's logo routine first. Rejected as
the first step; the GPU/timer trace is cheaper and already localizes the events.

### Reuse the temporary env-gated trace pattern

Add the same kind of temporary instrumentation used for the timer and palette
investigations: GP0 uploads (destination and values), the wordmark draw, VBlank,
timer register accesses (with values), CD/kernel-mapped I/O, and the shell PC.
Gate it with `PSX2_TRACE_INTRO` so the test suite stays quiet, and remove it
before the change closes.

### Compare against the expected sequence

The target is the wordmark drawn while the blue ramp is current, per the SCE
logo reference. Compare the observed transition ordering with the pre-timer
trace and the post-timer trace; the deltas show whether the recolor is triggered
by the same phase as the draw or by an independent event.

### Decision gate

- If the recolor is driven by a timer target/mode or VBlank count we can model,
  a bounded fix exists.
- If it is driven by CD or kernel state that is not emulated, apply the stop
  rule and record the limitation rather than expanding into BIOS internals.

### Stop rule

No BIOS kernel/CD protocol emulation. If the trigger needs that depth, stop,
record the finding, and leave the intro color as a known limitation.

## Findings

Three windowed traces produced identical emulated steps:

```text
blue ramp   (192,480) = 0x4E51   step 27,497,247   vbl 145
gold ramp   (192,480) = 0x0016   step 42,278,866   vbl 224
wordmark    GP0 0x2C draw        step 51,713,991
```

At every transition Timer1 reads:

```text
MODE = 0x148   EXTC=1 (hblank clock), ZRET=1, REPT=1
COMP = 0xFFFF
COUNT = 0
```

The shell's phase wait reads `0x1F801110` at `0x80059D84`/`0x80059CA4`; every
read returns 0.

### Classification: missing Timer1 hblank clock

The shell configures Timer1 for the **hblank** clock (`MODE` bit 8). The timer
implementation only counts the system clock and deliberately holds `EXTC=1`
channels at zero, so the counter never advances. The phase waits therefore run
on the shell's fallback timing, and the gold recolor happens before the wordmark
draw instead of the intended hblank-based sequence.

The specific register is Timer1 `MODE=0x148` and `COMP=0xFFFF`; the counter is
stuck at 0.

### Palette placement is ruled out

- The CLUT addresses and values are correct: `(192,480)` held `0x4E51` then
  `0x0016`, and the wordmark samples those exact values.
- The differentiator is the timer mode, not the palette path.
- The same addresses were blue in the earlier phase, so there is no off-by-N
  or channel conversion error.

### Fix direction

Implement the external clock sources in the timer subsystem: advance Timer1
from GPU hblank events and Timer0 from the dotclock, while keeping the system
clock path. The follow-up change would touch:

- `src/v2/timers.*`: accept a second clock input for channels with `EXTC=1`;
- `src/v2/machine.*` / `gpu.*`: expose hblank/scanline transitions per step and
  pass the ticks to the timers;
- verification that the wordmark draws while the blue ramp is current, plus the
  timer probe and the full test suite.

This is a bounded GPU-clock fix, not BIOS kernel/CD work, so the stop rule does
not apply. Suggested follow-up change: `add-timer-hblank-source`.

## Risks / Trade-offs

- **Instrumentation perturbs timing** -> use emulated step counts for ordering,
  repeat the trace across runs, and remove the instrumentation before closing.
- **The wordmark may intentionally be gold in this phase** -> compare with the
  reference and the earlier traces before declaring a bug.
- **The shell is a rabbit hole** -> apply the stop rule; the goal is a supported
  fix direction, not a BIOS reimplementation.
- **Timer semantics could still differ from hardware** -> verify the shell's
  `MODE`/`COMP` values and target transitions in the trace.

## Migration Plan

No data or code migration. Investigation artifacts are temporary and removed
before the change is archived.

## Open Questions

None blocking; whether the current BIOS ever shows the blue wordmark with the
phase trigger missing is the investigation target itself.
