# Tasks

## 1. Confirm the acknowledge/re-raise baseline

- [x] 1.1 Reproduce the Rayman stall with `psx2 --headless roms/SCPH1001.BIN --cd "<cue>" --debug-json 0 --debug-wait` and run to the `VSync: timeout` loop; verify `read 0x1F801070 8` shows IRQ7 pending and `read 0x80079D9C 4` stays zero.
- [x] 1.2 Capture `psx2_dbg trace device --region irq` around an `I_STAT` acknowledge; verify the trace shows the bit-7 acknowledge followed by a new IRQ7 request without an intervening SIO0 completion.
- [x] 1.3 Add a bounded `--limit N` filter to `trace device` and verify a filtered IRQ trace fits the 16 KiB response cap while containing the acknowledge and re-request entries.

## 2. Make I_STAT acknowledgement controller-only

- [x] 2.1 Remove the `sio0_complete_at_ack` call and the IRQ7 re-raise from `machine_interrupts_write`; verify `cmake --build --preset x64-windows-rel --target psx2 psx2_dbg psx2_test` succeeds.
- [x] 2.2 Remove the `sio0_complete_at_ack` declaration and definition; verify no callers remain with a repository search and the build still succeeds.
- [x] 2.3 Verify `sio0_complete_transfer` requests IRQ7 once for an intermediate byte and not for the final byte; verify with the trace plus the existing SIO0 register checks in `psx2_test`.

## 3. Keep the deferred response inside the firmware window

- [x] 3.1 Measure the BIOS acknowledge and SIO0 completion times with the trace; verify the received byte and `/ACK` remain visible after the stale-interrupt acknowledge and before the `/ACK` timeout.
- [x] 3.2 If the window is missed, adjust `SIO0_TRANSFER_CYCLES` or add an SIO0-owned stale-ack timer; no adjustment was needed because the measured poll completed with the existing delay.
- [x] 3.3 Verify an `I_STAT` bit-7 acknowledge leaves `transfer_active` true until the deferred completion; verify with a trace or a live `fields sio0` query.

## 4. Verify the SIO0 poll and isolate the remaining VBlank failure

- [x] 4.1 Break at the pad poll's `I_STAT` read (`0x45E4`) and verify `I_STAT=0x81`, `sio0.irq=1`, `sio0.ack_level=1`, and pad phase 1; this confirms the SIO0 poll completes without the acknowledge hook.
- [x] 4.2 Confirm the remaining failure is VBlank event dispatch: the BIOS VBlank handler `0x8005A5E0` is not reached, the counter at `0x80079D9C` stays zero, and the guest waits in the BIOS pad-init loop at `0xBFC09188..0xBFC091B0`; record the evidence in `follow-up.md` and `fix-vblank-event-dispatch`.

## 5. Regression and documentation

- [x] 5.1 Build `psx2`, `psx2_dbg`, `psx2_test`, `psx2_test_cpu`, and `psx2_test_peterlemon`; verify `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` passes.
- [x] 5.2 Run `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`; verify all cases pass.
- [x] 5.3 Document the bounded `trace device --limit` usage and cycle stamps in `docs/agent-debugging.md`; verify the documented command runs as written.
- [x] 5.4 Record the SIO0 acknowledge/completion trace and the remaining VBlank evidence in `verification.md`; verify the SIO0 trace shows the transfer completing after the acknowledge and the follow-up records the zero VSync counter.

## Workflow follow-up

- Archive this SIO0 acknowledge change after review.
- Continue the VBlank failure in `fix-vblank-event-dispatch`.
- Sync the updated `emulator/interrupts` and `emulator/sio0` specs during archive.
