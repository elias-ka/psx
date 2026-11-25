# Design

## Context

See `proposal.md` - Why. The SIO0 acknowledge fix is already in place:

- `I_STAT` bit-7 acknowledge no longer completes a transfer or re-raises IRQ7.
- The pad poll completes (`I_STAT=0x81`, `sio0.irq=1`, pad phase 1).
- Rayman no longer prints `VSync: timeout` by 600M cycles, but it still waits in
  the BIOS pad-init loop at `0xBFC09188..0xBFC091B0`.

The remaining failure is VBlank event dispatch:

- The priority-1 VBlank wrapper at `0x18BC` is in the exception chain.
- It checks `I_MASK` bit 0 and `I_STAT` bit 0, then calls `0x1B44` (the event
  delivery path) with `a0=0xF2000003` and `a1=2`.
- The BIOS VBlank handler at `0x8005A5BC` (increment at `0x8005A5E0`) is never
  reached; the VSync counter at `0x80079D9C` stays zero.
- The priority-2 pad/card path at `0x4A1C` writes `I_STAT=0xFFFFFFFE`, clearing
  bit 0 without the VBlank handler having incremented the counter.
- `ps1_docs/system/interrupts.md` defines the edge/acknowledge semantics;
  `ps1_docs/kernelbios/interrupt-exception-handling.md` describes the
  priority-chain dispatch.

## Goals / Non-Goals

**Goals:**

- Identify whether the VBlank handler is missing from the `F2000003` event
  control block, or whether the emulator fails to dispatch the event.
- Fix the confirmed emulator behavior so the guest VBlank handler runs once per
  field and the kernel VSync counter advances.
- Preserve the SIO0 acknowledge fix and all existing interrupt-controller
  semantics.
- Add the smallest bounded trace needed to observe the wrapper, event pointer,
  and handler entry.

**Non-Goals:**

- Reintroducing an `I_STAT` side effect or writing BIOS kernel variables.
- Emulating the BIOS event scheduler or replacing the real BIOS.
- Changing GPU VBlank timing unless the trace proves it is the cause.
- Fixing the SCPH5502 Reserved Instruction / A0(40h) boot failure.

## Decisions

### Trace the wrapper and event path before changing behavior

Use the existing device trace plus a small handler-entry trace to record:

- whether `0x18BC` runs for a VBlank field;
- the `0x1B44` call and its `0xF2000003` argument;
- the `F2000003` event control block's function pointer;
- the `0x800DFF40` callback pointer;
- whether `0x8005A5BC`/`0x8005A5E0` is ever entered.

The investigation decides between two outcomes:

1. The event handler is correctly registered but the emulator does not dispatch
   it -> fix interrupt/exception ordering or the event delivery path.
2. The handler pointer was replaced by the pad driver -> identify the hardware
   behavior that caused that replacement and fix that, not the BIOS memory.

### Prefer a hardware fix over a BIOS data patch

The project runs the real BIOS. Do not increment `0x80079D9C`, patch the event
control block, or special-case Rayman. If the trace proves the guest installs a
different handler, the fix belongs in the hardware/device behavior that made
that path differ.

### Keep the SIO0 acknowledge fix

`machine_interrupts_write` stays controller-only. Any further SIO0 timing work
must be owned by SIO0, not by an `I_STAT` side effect.

### No new allocation

The trace uses the existing bounded ring in `DebugServer`; any new trace fields
are fixed-size. `Machine` and `Sio0` remain arena-owned.

## Risks / Trade-offs

- **The failure is guest/BIOS behavior, not emulator behavior** -> Document it
  as a compatibility limitation and do not add a BIOS shim. Surface the finding
  before expanding scope.
- **Tracing every handler entry is noisy** -> Use a bounded, filtered trace and
  only enable it for the selected run.
- **A fix changes interrupt ordering and regresses other games** -> Keep the
  change local to VBlank dispatch; rerun CPU/GPU/SPU suites and the existing
  debug-server tests.
- **The pad driver’s VBlank callback is the only handler** -> The trace must show
  whether `0x8005A5BC` or `0x4A1C` is the event target before selecting a fix.

## Open Questions

The root cause is unresolved by design and is the first implementation task.
The task breakdown does not depend on which of the two trace outcomes is true;
each outcome has its own fix path.
