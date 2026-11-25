# Proposal

## Why

Rayman (Europe) is a PAL game. Its intended PAL BIOS, `SCPH5502.BIN`, hangs
after `KERNEL SETUP!`; even a BIOS-only boot with no disc hangs. The NTSC
`SCPH1001.BIN` gets farther, which is why the earlier VBlank and card-init work
used it, but that is not the game's native path.

The PAL failure is a Reserved Instruction exception at EPC `0x8005A2F4`, a
location inside the relocated BIOS kernel image that contains data rather than
valid code. The BIOS then enters A0(40h)
`SystemErrorUnresolvedException`, whose A0 table entry at `0x300` points back to
the A0(0x40) stub, so it intentionally self-jumps forever. The original fault,
not the A0(40h) hang, is the defect.

This change isolates the PAL BIOS boot failure so Rayman can run on its native
region instead of relying on the NTSC BIOS side path.

## What Changes

- Trace `SCPH5502.BIN` from `0xBFC00000` to the first fault and record CP0
  `CAUSE`, `EPC`, `BadVAddr`, the A0 table entry, and the executed RAM/ROM
  source bytes.
- Compare the relocated kernel RAM (`0x800468FD..0x80098000`) with its BIOS
  source (`0xBFC2E8FD..`) to determine whether the copy or a later pointer/jump
  is wrong.
- Inspect the A0 table setup and the return/jump path that reaches
  `0x8005A2F4`; identify whether a CPU instruction, bus access, or exception
  behavior differs from hardware.
- Fix the confirmed emulator behavior. Do not patch BIOS memory, skip the
  exception, or special-case the PAL BIOS.
- Validate that `SCPH5502.BIN` reaches at least the BIOS shell and that Rayman
  (Europe) progresses beyond the point where it hangs today.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/cpu`: add that execution from relocated BIOS RAM reports faults at
  the executed instruction and preserves the faulting address and delay-slot
  state through exception entry.

## Impact

- `src/v2/cpu.cpp` / `src/v2/cpu.h` if instruction fetch, RI delivery, or
  exception entry is wrong.
- `src/v2/bus.cpp` / `src/v2/machine.cpp` if the BIOS-to-RAM relocation or
  cached-RAM execution is wrong.
- `psx2_test` and the CPU/PeterLemon/GPU/SPU ROM suites; a headless
  `SCPH5502.BIN` boot is the end-to-end gate.
- Out of scope: the NTSC card-init and VBlank investigations already captured
  separately, GPU timing, LLDB behavior, and any BIOS/game shim.
