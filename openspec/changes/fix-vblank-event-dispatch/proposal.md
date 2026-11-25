# Proposal

## Why

After the SIO0 acknowledge fix in `fix-vblank-vsync-timeout`, Rayman (Europe) on
`SCPH1001.BIN` no longer spams `VSync: timeout`, but it still does not reach
gameplay. The guest waits in the BIOS pad-init loop at
`0xBFC09188..0xBFC091B0`; the status words it polls at
`0xA001B9D0..0xA001B9EF` stay zero. The BIOS VBlank handler increment at
`0x8005A5E0` is never reached and the kernel VSync counter at `0x80079D9C`
stays zero.

The priority-1 VBlank wrapper at `0x18BC` is present and sees `I_STAT` bit 0,
and the pad/card path at `0x4A1C` clears bit 0, but the VBlank handler does not
run. The VBlank event dispatch path (`0x18BC` -> `0x1B44` -> the `F2000003`
event control block) needs to be traced and fixed. This is a separate defect
from the SIO0 acknowledge contract and is isolated here.

## What Changes

- Trace the priority-1 VBlank wrapper at `0x18BC`, its `0x1B44` call, the
  `F2000003` event control block, and the callback pointer at `0x800DFF40`.
- Identify whether the pad driver replaces the VBlank event handler or whether
  the emulator drops the dispatch through interrupt/exception ordering.
- Fix the confirmed emulator behavior so the guest VBlank handler runs once per
  field and the kernel VSync counter advances.
- Keep the SIO0 acknowledge fix from `fix-vblank-vsync-timeout`; do not
  reintroduce an `I_STAT` side effect and do not write BIOS kernel variables.
- Validate that Rayman reaches gameplay without `VSync: timeout`, the VBlank
  handler is reached each field, and the existing CPU/GPU/SPU ROM suites pass.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/interrupts`: add that VBlank delivery is independent of controller
  requests; a controller request or acknowledge must not clear, suppress, or
  preempt a pending VBlank request.

## Impact

- `src/v2/interrupts.cpp` / `src/v2/interrupts.h` if the confirmed fix changes
  request bookkeeping.
- `src/v2/machine.cpp` and `src/v2/cpu.cpp` if VBlank exception delivery or
  ordering is wrong.
- `src/v2/debug_server.cpp`: trace evidence for the VBlank wrapper, event
  pointer, and handler entry.
- `psx2_test` and the CPU/PeterLemon/GPU/SPU ROM suites; headless Rayman is the
  end-to-end gate.
- Out of scope: the SIO0 acknowledge fix already landed, the SCPH5502 Reserved
  Instruction / A0(40h) boot failure, GPU VBlank timing, LLDB behavior, and
  game-specific boot shims.
