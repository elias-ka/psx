# Tasks

## 1. Two-phase byte timing

- [ ] 1.1 Add an explicit SIO0 phase (`idle`, `transfer`, `ack`) with
  `transfer_cycles` and `ack_cycles` to `src/v2/sio0.h`, and build
  `psx2 psx2_dbg psx2_test` to verify it compiles cleanly.
- [ ] 1.2 Start the transfer deadline with `BAUD * 8` and the ACK deadline
  with 450 cycles for a controller or 170 for a memory card; verify with
  `psx2_dbg` that a `BAUD=88h` transfer completes after 1088 cycles and that
  `STAT` bit 1 is set before bit 7.
- [ ] 1.3 Move the device byte exchange (`pad_receive` / `memory_card_receive`)
  to the transfer deadline and leave only `/ACK` for the second deadline;
  verify the returned byte is readable before `/ACK` asserts.
- [ ] 1.4 Keep `/ACK` asserted until the next DR write and release it when the
  next transfer starts; verify `STAT` bit 7 toggles once per acknowledged byte.

## 2. Interrupt request model

- [ ] 2.1 Replace the single `irq` flag with an `irq_line` request plus
  `ack_irq`/`rx_irq`/`tx_irq` sources, and gate `ack_irq` on CTRL bit 12;
  verify an ACK with bit 12 clear sets `STAT` bit 7 but not `I_STAT` bit 7.
- [ ] 2.2 Add a consumed `irq_edge` and make `machine.cpp` raise `I_STAT` bit 7
  from it; verify a single raise per enabled ACK and no re-raise after the
  guest acknowledges `I_STAT`.
- [ ] 2.3 Set `STAT` bit 9 from CTRL bit 11 on a received byte and from CTRL
  bit 10 on a DR write; verify both with `psx2_dbg fields sio0`.
- [ ] 2.4 Clear the request on CTRL bit 4 and on a port reset; verify
  `STAT` bit 9 reads zero afterwards and a new event sets it again.

## 3. Memory card packet ends

- [ ] 3.1 Send the read end byte `47h` with no `/ACK`; verify the following
  transfer produces no card response and the next `81h` starts a new packet.
- [ ] 3.2 Send the write end byte (`47h`, `4Eh`, or `FFh`) with no `/ACK`;
  verify the transfer after it gets no card response.
- [ ] 3.3 Send the ID command's final byte `80h` with no `/ACK`; verify the
  transfer after it gets no card response.
- [ ] 3.4 Reply to an unsupported card command with the flag byte and no
  `/ACK`; verify the byte returns the flag and the packet aborts.

## 4. Debug surface

- [ ] 4.1 Add `sio0.phase`, the two deadlines, `irq_line`, and the source flags
  to `debug_state_schema.inc`; verify `psx2_dbg fields sio0` lists each field
  with a live value.
- [ ] 4.2 Update `docs/debug-state.md` and the pad/card recipe in
  `docs/agent-debugging.md`; verify the documented command runs as written.

## 5. Integration check

- [ ] 5.1 Build `psx2`, `psx2_dbg`, `psx2_test`, `psx2_test_cpu`, and
  `psx2_test_peterlemon`; verify `ctest --test-dir out/build/x64-windows -R psx2
  --output-on-failure` passes.
- [ ] 5.2 Run `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`
  and verify every case passes.
- [ ] 5.3 Boot Rayman (Europe) on `roms/SCPH-102B.BIN` and verify the BIOS card
  scan sends `81h` and advances `0xA001B9D0`; if it still stalls, record the
  SIO0 trace and the last `/ACK` state in the change.
- [ ] 5.4 Record the exact commands and responses in
  `openspec/changes/complete-sio0-pad-card/verification.md`.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Sync the updated `emulator/sio0` and `emulator/memory-card` specs during archive.
- Fold the remaining `fix-card-pad-init` work into this change or close it as
  superseded.
