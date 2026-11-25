# Design

## Context

See `proposal.md` - Why. Current evidence from the PAL BIOS:

- `SCPH5502.BIN` hangs after `KERNEL SETUP!`; a BIOS-only boot also hangs, so
  this is not Rayman-specific.
- The boot copies roughly 333 KiB from `0xBFC2E8FD` to `0x800468FD` using a
  byte `lbu`/`sb` loop. The copy is slow but progresses.
- At about 95M cycles the PC reaches the low-RAM A0 dispatcher and then
  `0x8005A2F4`, which is data in the relocated kernel.
- CP0 reads `CAUSE=0x28` (Reserved Instruction) and `EPC=0x8005A2F4`.
- The A0 table entry at `0x300` is `0xBFC0D8E0`, the A0(0x40) stub, so A0(40h)
  self-jumps and hangs.
- `SCPH1001.BIN` gets past this point, so the difference is PAL-BIOS-specific.

## Goals / Non-Goals

**Goals:**

- Identify whether the first fault is caused by incorrect relocation, a bad
  function pointer/jump, or CPU exception/instruction-fetch behavior.
- Record the faulting word, its BIOS source, the caller/return path, and the A0
  table state before the fault.
- Fix the confirmed emulator behavior so `SCPH5502.BIN` reaches at least the
  shell and Rayman PAL progresses.
- Keep exception reporting faithful: EPC and BD must describe the executed
  instruction, not the A0 handler.

**Non-Goals:**

- Patching BIOS memory, skipping the RI exception, or special-casing
  `SCPH5502.BIN`.
- The NTSC card-init/VBlank investigations, GPU timing, or LLDB behavior.
- Cycle-accurate BIOS relocation timing.

## Decisions

### Reproduce and snapshot the first fault

Boot `SCPH5502.BIN` with `--debug-json 0 --debug-wait`, run in bounded chunks,
and stop at the first `0x8005A2F4` execution or the A0 dispatcher. Read CP0,
the A0 table, the stack/return addresses, and the guard words around the fault.

Alternative: infer the fault from the final A0 hang. Rejected - the A0(40h)
path is intentional and hides the original fault.

### Distinguish relocation corruption from a bad jump

Compare `0x800468FD..0x80098000` with the BIOS source range
`0xBFC2E8FD..0xBFC80000`. If the bytes match, the copy is correct and the
defect is in the jump/pointer or CPU execution. If they differ, fix the
BIOS-to-RAM copy or bus path.

### Keep the fix at the observed behavior

If the trace shows a CPU instruction or exception-entry bug, fix that in the
CPU. If it shows a corrupted function pointer from a device or memory access,
fix that path. Do not write the A0 table, the VSync counter, or card status
words.

### Bounded tracing

Use the existing `trace hits`, breakpoints, and device traces. The PAL boot is
long; run in bounded chunks and snapshot the exact fault rather than tracing the
whole boot.

## Risks / Trade-offs

- **The fault is guest/BIOS behavior** -> Record the compatibility limitation
  and pause rather than adding a BIOS shim.
- **The relocated copy is correct but the jump target is data on real hardware
  too** -> Re-check the BIOS version/region and the A0 table patch path before
  changing the CPU.
- **A CPU fix changes exception timing** -> Rerun the CPU/PeterLemon/GPU/SPU
  suites and the SCPH1001 boot.
- **Long PAL boot** -> Use bounded chunks and snapshots; avoid full trace
  capture across the 95M-cycle copy.

## Open Questions

The first fault's cause is unresolved by design and is the first implementation
task. The task breakdown covers both relocation corruption and CPU/exception
fault paths.
