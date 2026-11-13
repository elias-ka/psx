# Proposal

## Why

Timer1 is now implemented and verified, but the SCE intro wordmark still renders
gold/red instead of dark blue. With timers running, the blue ramp is current from
about 4.5 s to 7.4 s, the gold ramp starts at about 7.4 s, and the first
wordmark draw is about 9.3 s; the shell then holds the gold phase for more than
17 s. The remaining blocker is the shell's phase trigger (kernel event, timer
target, or CD activity), not the timer counter.

## What Changes

- No code, behavior, or spec change yet. This captures the post-timer evidence
  and scopes the next investigation.
- Next: trace the shell's phase trigger, including the Timer1 mode/target it
  waits on, VBlank counting, and CD/kernel activity, then decide whether a
  high-level fix is in scope.
- Out of scope: BIOS kernel or CD protocol emulation. If the trigger needs that
  depth, apply the stop rule and record the limitation.

## Capabilities

### New Capabilities

<!-- None. -->

### Modified Capabilities

<!-- None. Note-only capture; skip_specs is set in .openspec.yaml. -->

## Impact

No code or dependency impact yet. The note is reference material for the next
change.

## Evidence

- Timer subsystem: `emulator/timers` (archived
  `2026-11-13-add-ps1-timers`). The temporary probe passes 22/22 checks, and the
  regression suite passes (`ctest` 4/4, GPU 18/18, PeterLemon 29/29).
- Intro timeline with timers:

```text
t=4.5..7.4s   palette (192,480) = blue ramp (0x4E51)
t=7.4s+       palette (192,480) = gold ramp (0x0016)
t=9.3s        first wordmark draw (GP0 0x2C, CLUT 0x780C/0x7810/0x7814)
t=9.3..30s    gold wordmark, shell holds the phase
```

- The CLUT addresses and texture path are unchanged and correct: the same
  addresses held blue earlier and gold later, and the wordmark samples exactly
  what is there.
- The shell's palette recolor happens before the wordmark draw, even with a
  working Timer1. The next question is what triggers the recolor/draw phases.

## Next Step

Trace the shell's wait target and mode (Timer1 `MODE`/`COMP`), the VBlank count,
and any CD/kernel flags around 7.4 s and 9.3 s. Compare with a reference boot.
If the ordering depends on CD or kernel events, stop at the documented
limitation instead of expanding into BIOS internals.
