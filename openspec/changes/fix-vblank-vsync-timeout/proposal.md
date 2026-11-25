# Proposal

## Why

Rayman (Europe) on a headless NTSC BIOS (`SCPH1001.BIN`) reaches the game and
then spams `VSync: timeout`. Debugging with `psx2_dbg` found two separate
defects. This change fixes the first: an `I_STAT` acknowledge could complete an
SIO0 transfer and re-raise IRQ7 from inside the interrupt-controller write.

`machine_interrupts_write` called `sio0_complete_at_ack` when software
acknowledged IRQ7. That completed an in-flight transfer and raised IRQ7 again
from the acknowledge, violating the SIO0 contract that acknowledging the
interrupt controller does not change device state. The SIO0 transfer already
has its own deferred completion in `sio0_step`.

The remaining VBlank event-dispatch defect is captured separately in
`fix-vblank-event-dispatch`; this change intentionally does not claim to fix
the `VSync: timeout` symptom by itself.

## What Changes

- Remove the `I_STAT` acknowledge -> SIO0 transfer-completion/re-request hook
  from the interrupt-controller write path.
- Make SIO0 transfer completion and IRQ7 edges device-timed: a transfer
  completes through `sio0_step` after its deferred delay, and an `I_STAT`
  acknowledge never completes a transfer or raises IRQ7 by itself.
- Add `trace device --limit N` and cycle stamps so a filtered IRQ/SIO0 trace
  fits the 16 KiB response cap and the acknowledge/completion timing is
  visible.
- Verify the SIO0 pad poll still completes with the deferred delay and that
  existing CPU/GPU/SPU test ROMs still pass.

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
- `src/v2/sio0.cpp` / `src/v2/sio0.h`: remove `sio0_complete_at_ack`; keep
  completion in `sio0_step`.
- `src/v2/debug_server.cpp` / `src/v2/agent_protocol.cpp` /
  `docs/agent-debugging.md`: bounded device trace and cycle stamps.
- `psx2_test` and the CPU/PeterLemon/GPU/SPU ROM suites: regression coverage.
- Out of scope: VBlank event dispatch and the `VSync: timeout` symptom
  (`fix-vblank-event-dispatch`), the SCPH5502 Reserved Instruction / A0(40h)
  boot failure, GPU VBlank timing, LLDB behavior, and game-specific shims.
