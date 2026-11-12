# Proposal

## Why

With GPU command readiness and deferred DMA completion in place, the BIOS no
longer deadlocks in the SONY-logo flusher path. It now runs the shell's
per-frame VSync loop at about 50 Hz, but the visible output never advances past
the last SONY frame: both VRAM buffers stay unchanged for at least 30 seconds
and the display start stays at Y=241. The shell is waiting on a device
interaction that the v2 machine does not model, so the SCE-logo phase and the
shell that follows it are unreachable.

## What Changes

- Identify the boot-phase gate that stops the shell: trace the per-frame shell
  loop, the kernel event/scheduler path, and the first device register or BIOS
  syscall whose result never changes.
- Implement the minimal documented device behavior that releases that wait
  (expected to be one of: root-counter timers, CD-ROM status/command responses,
  or SIO controller status). The change does not commit to a full subsystem
  until the trace identifies which device gates the phase.
- Verify that booting SCPH1001 without a disc reaches the SCE-logo phase within
  a bounded emulated time, keeps the VSync frame counter advancing, and updates
  the display start through the normal shell path.

Affected v2 subsystem: `src/v2/machine.cpp` and `src/v2/bus` device
registration, plus the device module the trace identifies.

Explicitly out of scope:

- Loading or executing a CD-ROM game image, and the full CD filesystem.
- SPU audio and memory-card protocols beyond what the identified gate needs.
- Rasterizer changes for the SCE diamond; that is validated separately after
  the phase is reached.
- Any change to the frozen v1 emulator.

## Capabilities

### New Capabilities

- `emulator/boot`: observable BIOS boot progression from the SONY logo through
  the SCE logo without a disc, and the requirement that phase waits complete
  through modeled device state rather than wall-clock or shell-specific hacks.

### Modified Capabilities

<!-- None: the boot gate is expected to add device behavior rather than change
     an existing requirement. -->

## Impact

- `src/v2/machine.cpp`: device ticking or event delivery if the gate is
  time/event driven.
- `src/v2/bus`: registration of the device region the trace identifies.
- New `src/v2` device module for the identified gate, with state owned by the
  machine arena.
- `openspec/specs/emulator/boot/spec.md`: new capability.
- Hardware references: `ps1_docs/kernelbios/index.md`,
  `ps1_docs/kernelbios/event-functions.md`, `ps1_docs/system/timers.md`,
  `ps1_docs/cdr/cdromdrive.md`, and `ps1_docs/sio/controllersandmemorycards/`
  as the trace points to them.
