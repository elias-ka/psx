# Proposal

## Why

Rayman (Europe) on a headless NTSC BIOS (`SCPH1001.BIN`) reaches the game but
then spams `VSync: timeout`. Debugging with `psx2_dbg` shows the BIOS VSync
counter at `0x80079D9C` never advances, the BIOS VBlank handler at `0x8005A5BC`
never runs, and the pad/card interrupt path repeatedly acknowledges IRQ0 while
IRQ7 is being re-requested.

The immediate defect is in the SIO0/interrupt-controller interaction:
`machine_interrupts_write` calls `sio0_complete_at_ack` when software
acknowledges IRQ7. That completes an in-flight transfer and raises IRQ7 again
from inside the `I_STAT` acknowledge. The SIO0 specification already requires
that acknowledging the interrupt controller does not change device state. The
re-requested pad interrupt keeps the pad/card handler active and the BIOS VBlank
handler never maintains the kernel VSync counter.

The PAL BIOS (`SCPH5502.BIN`) fails earlier with a Reserved Instruction at
`0x8005A2F4` and then hangs in A0(40h) `SystemErrorUnresolvedException`. That is
a separate boot defect and is explicitly out of scope here.

## What Changes

- Remove the `I_STAT` acknowledge -> SIO0 transfer-completion/re-request hook
  from the interrupt-controller write path.
- Make SIO0 transfer completion and IRQ7 edges device-timed: a transfer
  completes through `sio0_step` after its deferred delay, and an `I_STAT`
  acknowledge never completes a transfer or raises IRQ7 by itself.
- Adjust the SIO0 deferred response delay only if needed to keep the firmware's
  response observable after its stale-interrupt acknowledge and before its
  `/ACK` timeout.
- Add bounded IRQ/SIO0 trace evidence to the existing debug trace so the
  no-re-raise behavior and IRQ0 delivery can be verified with `psx2_dbg`.
- Validate that a Rayman (Europe) boot no longer emits `VSync: timeout`, that
  the BIOS VBlank handler increments the kernel VSync counter once per field,
  and that existing CPU/GPU/SPU test ROMs still pass.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/interrupts`: add that acknowledging an `I_STAT` source is
  controller-only and must not change device state or re-request the same
  source.
- `emulator/sio0`: change transfer completion and IRQ7 timing so they are
  owned by the SIO0 transfer deadline, not by an interrupt-controller
  acknowledge.

## Impact

- `src/v2/machine.cpp`: remove the `sio0_complete_at_ack` call and IRQ7
  re-raise from `machine_interrupts_write`.
- `src/v2/sio0.cpp` / `src/v2/sio0.h`: remove or retire
  `sio0_complete_at_ack`; keep completion in `sio0_step`; tune the deferred
  delay only if the firmware window requires it.
- `src/v2/debug_server.cpp` / `docs/agent-debugging.md`: document the bounded
  IRQ/SIO0 trace used for validation.
- `psx2_test` and the CPU/PeterLemon/GPU/SPU ROM suites: regression coverage.
- Out of scope: the SCPH5502 Reserved Instruction / A0(40h) boot failure, GPU
  VBlank timing, LLDB behavior, and any game-specific boot shim.
