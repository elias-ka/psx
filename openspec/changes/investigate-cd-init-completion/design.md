# Design

## Context

`openspec/changes/investigate-sotn-stall/design.md` records the measurement:

- The wait loop calls the Timer 1 elapsed-time helper at `80015308` 4239 times
  per field, checks the VSync flag at `8003C2BA`, and exits only when the byte
  at `80032D80` becomes nonzero.
- No CD-ROM register access happens during the wait. The drive is idle after
  the BIOS boot `Nop`.
- The retry counter at `8003927C` is bounded by `0x3C0000`, reached after
  roughly 16 s; the timeout path calls `8001AB2C`, which resets the CD
  subsystem, and the following `Init`/`Demute`/`ReadN` sequence works.

## Goals / Non-Goals

**Goals:**

- Identify the event that should set `80032D80` during CD init.
- Decide whether the emulator loses a CD completion, mis-orders its responses,
  or never raises an IRQ the BIOS handler needs.
- Record a concrete fix for a follow-up change.

**Non-Goals:**

- Implementing the fix.
- XA audio, CDDA, read-speed, or timing work.

## Decisions

### Capture the CD side with cycle stamps

`--trace-cd` currently logs commands, responses, IRQ2 edges, and sectors without
a cycle, so they cannot be aligned with the traced field. For this
investigation, add the cycle to the existing CD trace lines (or add a parallel
timestamped log). That keeps the change diagnostic and makes the gap between
the boot `Nop` and the forced reset measurable.

### Trace the game callback, not only the hardware

`--trace-dev` already logs every CD register access with its PC. The missing
link is likely a software callback invoked by the BIOS IRQ handler: instrument
the handler entry or add a watch on the code that writes `80032D80`. A
watchpoint on a RAM byte is out of scope for the current trace, so start with a
PC watch on the IRQ path and the callback address once disassembly identifies
it.

### Compare with the documented boot sequence

Read `ps1_docs/cdr/cdromdrive.md` (Getstat/Nop, response queue, IRQ cause) and
`ps1_docs/kernelbios/cdrom-functions.md` (BIOS event/callback delivery) to name
the expected event. Do not guess from memory.

## Risks / Trade-offs

- **The state byte is set by game code synchronously, not by an IRQ.** → Trace
  the caller chain before assuming a hardware defect.
- **Adding timestamps perturbs the CD trace only.** → Acceptable; the change is
  diagnostic and the field trace already perturbs its field.
- **The fix could be SotN-specific.** → Prefer a documented CD behavior; if the
  workaround would be game-specific, stop and record why.

## Migration Plan

1. Add cycle stamps to the CD trace.
2. Run SotN through the first CD wait and align the traces.
3. Identify the expected completion and the code that should consume it.
4. Capture the fix as a separate change; keep this change diagnostic.
