# Design

## Context

See `proposal.md` — Why. The relevant current state:

- `machine_step` runs one CPU instruction, drains pending DMA, advances the GPU
  scanline clock, and updates the CPU interrupt line. Device state lives in
  `Machine` and is routed through `machine_io_read`/`machine_io_write` on the
  bus at `0x1F801000`.
- The bus serves RAM, BIOS, scratchpad, GPU, DMA, and interrupts. Timers
  (`0x1F801100`), CD-ROM (`0x1F801800`), SIO (`0x1F801040`), and SPU are not
  modeled.
- The post-DMA-fix boot runs the shell's kernel `VSync` wait at
  `0x80059C80`/`0x80059DA4` at about 50 Hz, and the frame counter at
  `0x80079D9C` advances, but VRAM is unchanged for 30+ seconds and the display
  start stays at `(0, 241)`.
- The shell enters its boot sequence at `0x80030000`, calls `VSync` once per
  frame, then runs per-phase helpers. The phase state is in shell BSS around
  `0x8008xxxx`; the gate that never clears is not yet identified.

The proposal's new capability is validated by observable VRAM and frame-counter
behavior; the exact device is deliberately left to the trace.

## Goals / Non-Goals

Goals:

- Identify the exact wait or device poll that freezes the boot between the SONY
  and SCE phases.
- Add the smallest documented device behavior that releases the wait and keeps
  the shell's per-frame loop running.
- Keep the added state in `Machine` and the arena model; no per-frame
  allocation, no heap.

Non-goals:

- A complete CD-ROM drive, filesystem, or game loader.
- SPU audio, memory-card protocol completeness, or pad emulation beyond the
  identified gate.
- Changing the GPU rasterizer; the SCE diamond is validated after the phase is
  reached.

## Decisions

### Diagnose with host-visible state before adding a device

Add an environment-gated trace (removed before completion) that records the
shell's per-frame control flow, the kernel scheduler/event path, and the first
I/O or BIOS-syscall result that never changes. Prefer a small trace over
guess-implementing timers, CD-ROM, and SIO at once: those are three sizeable
subsystems and only one is likely to gate the logo.

Alternative considered: implement root-counter timers and CD-ROM status stubs
immediately. Rejected because it expands the change into several subsystems
without evidence, and hidden timing bugs would be hard to attribute.

### Model the identified device as plain machine-owned state

Follow the existing device pattern: a POD struct in `Machine`, reset from
`machine_reset`, a read/write handler registered on the bus, and optional
per-step progress driven from `machine_step` in CPU cycles. Registers and bit
layouts follow the matching `ps1_docs` page, with the doc path cited at each
non-obvious field.

If the gate is an event/timeout wait, drive it from an emulated time source
already advanced per step (CPU cycles or the existing GPU line clock) rather
than host time. This preserves the spec requirement that pacing does not change
the phase sequence.

Alternative considered: stub the polled register with a constant "ready" value.
Rejected because it violates the no-shell-bypass requirement and would not
survive a different BIOS or a game that uses the same device.

### Validate with the existing headless capture method

Reuse the VRAM capture and frame-counter probe used for the display change:
run `psx2 --headless roms/SCPH1001.BIN`, sample the visible rectangle and
`0x80079D9C`, and confirm the SONY logo is followed by the SCE logo with the
frame counter still advancing. This keeps hardware validation on the ROM, per
the project's testing rule, instead of adding hardware unit tests.

## Risks / Trade-offs

- **Scope creep into a full CD-ROM or timer subsystem** → only implement the
  registers and responses the trace shows the shell waiting on; record the
  rest as follow-up.
- **The trace identifies a GPU or DMA cause instead** → stop and update the
  proposal/specs before implementing; do not fold a GPU fix into this change
  silently.
- **A minimal device response lets the boot advance but later phases hang** →
  verify at least the SCE-logo phase and the following shell frame loop; note
  any new wait rather than patching it ad hoc.
- **Timing-sensitive behavior differs between traced and untraced runs** →
  compare the phase sequence by emulated frame count, not host seconds, and
  remove the trace before final verification.

## Migration Plan

No data or API migration. The change adds runtime device behavior; rolling back
means removing the new module and its bus registration.

## Open Questions

- Which device gates the phase (timers, CD-ROM, or SIO)? Answered by the trace
  task before any device code is written.
