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
- [x] 3.2 If the window is missed, adjust `SIO0_TRANSFER_CYCLES` or add an SIO0-owned stale-ack timer; verify the pad driver completes a poll without a timeout and document the chosen timing in `design.md`.
- [x] 3.3 Verify an `I_STAT` bit-7 acknowledge leaves `transfer_active` true until the deferred completion; verify with a trace or a live `fields sio0` query.

## 4. Validate the VBlank/VSync path

- [ ] 4.1 Boot Rayman (Europe) on `SCPH1001.BIN` through the real disc path and verify no `VSync: timeout` appears after the game starts, and `read 0x80079D9C 4` advances once per field.
- [ ] 4.2 Break at the BIOS VBlank handler increment (`0x8005A5E0`) and verify it is reached each field while the game is running.
- [x] 4.3 If the IRQ storm is gone but the VBlank handler still does not run, stop this change and capture a separate follow-up for VBlank event delivery; record the evidence in a change note.

## 5. Regression and documentation

- [x] 5.1 Build `psx2`, `psx2_dbg`, `psx2_test`, `psx2_test_cpu`, and `psx2_test_peterlemon`; verify `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` passes.
- [x] 5.2 Run `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`; verify all cases pass.
- [ ] 5.3 Verify the pad driver and controller protocol still work: run the BIOS/controller ROM or a headless Rayman boot and confirm the pad poll completes without an SIO0 timeout.
- [x] 5.4 Document the bounded `trace device --limit` usage in `docs/agent-debugging.md`; verify the documented command runs as written.
- [ ] 5.5 Record the exact Rayman commands and responses in `openspec/changes/fix-vblank-vsync-timeout/verification.md`; verify the recorded `trace device` output shows no IRQ7 re-raise from the acknowledge and a non-zero VSync counter.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Sync the updated `emulator/interrupts` and `emulator/sio0` specs during archive.
