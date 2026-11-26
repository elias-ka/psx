# Tasks

Sections 1-2 record the revision that landed: synchronous exchange plus a
sticky controller request. Section 3 is the remaining fix found by the Rayman
`PAD_init2` probe; section 5.3 stays open until it passes.

## 1. Synchronous exchange

- [x] 1.1 Exchange the byte with the addressed device in the service pass and
  make the reply readable from DR immediately; verify with `psx2_dbg` that a
  write of `01h` then a DR read returns `FFh` with no transfer wait.
- [x] 1.2 Advance the device state only on DR writes; verify a STAT read between
  two writes does not repeat or complete the exchange.
- [x] 1.3 Keep `/ACK` as a latch in STAT bit 7, cleared by a STAT read or by the
  controller request; verify it toggles once per acknowledged byte.
- [x] 1.4 End a card packet without `/ACK` on its final byte; verify the next
  transfer gets no card response.

## 2. Interrupt request model

- [x] 2.1 Raise the controller request from a device reply with `/ACK` and keep
  it asserted, re-raising on every service pass, until CTRL.4 or a port reset;
  verify `I_STAT` acknowledgment alone does not clear the device-side request.
- [x] 2.2 Clear the request on CTRL.4 and on a port reset; verify STAT.9 reads
  zero and a later reply sets it again.
- [x] 2.3 Expose `sio0.irq`, `ack`, `rx_pending`, `rx`, and the request timing in
  the debug schema; verify `psx2_dbg fields sio0` lists each field with a live
  value.

## 3. Controller request window

- [ ] 3.1 Replace the five-pass/three-pass step counter with a cycle countdown
  (`SIO0_TRANSFER_CYCLES`, about 1500 cycles) anchored at the DR write; build
  `psx2`, `psx2_dbg`, and `psx2_test`.
- [ ] 3.2 Raise the request only when the countdown reaches zero and keep it
  sticky; verify a CTRL.4 / `I_STAT` acknowledge at ~400 cycles after the write
  does not cancel the request that arrives at ~1500 cycles.
- [ ] 3.3 Replace `irq_steps` with the countdown field (`irq_wait_cycles`) in
  `debug_state_schema.inc`; update the pad/card recipe in
  `docs/debug-state.md` and `docs/agent-debugging.md`; verify the documented
  commands run as written.
- [ ] 3.4 Update `test_sio0_registers` for the countdown; verify the reply is
  still immediate and the request is not raised before the window.
- [ ] 3.5 Verify `PAD_init2` on `roms/SCPH-102B.BIN` sends `42h`, reads `41h`
  and `5Ah`, and returns a valid pad type; verify the game stops retrying
  `PadInit`.

## 4. Memory card packet ends

- [x] 4.1 Send the read end byte `47h` with no `/ACK`; verify the following
  transfer produces no card response and the next `81h` starts a new packet.
- [x] 4.2 Send the write end byte (`47h`, `4Eh`, or `FFh`) with no `/ACK`;
  verify the transfer after it gets no card response.
- [x] 4.3 Send the ID command's final byte `80h` with no `/ACK`; verify the
  transfer after it gets no card response.
- [x] 4.4 Reply to an unsupported card command with the flag byte and no
  `/ACK`; verify the byte returns the flag and the packet aborts.

## 5. Integration check

- [x] 5.1 Build `psx2`, `psx2_dbg`, `psx2_test`, `psx2_test_cpu`, and
  `psx2_test_peterlemon`; verify `ctest --test-dir out/build/x64-windows -R psx2
  --output-on-failure` passes.
- [x] 5.2 Run `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`
  and verify every case passes.
- [ ] 5.3 Boot Rayman (Europe) on `roms/SCPH-102B.BIN` and verify the BIOS pad
  probe detects the controller and the card scan sends `81h` and advances
  `0xA001B9D0`; if either stalls, record the SIO0 trace and the request state
  in the change.
- [x] 5.4 Record the exact commands and responses in
  `openspec/changes/complete-sio0-pad-card/verification.md`.
- [ ] 5.5 Re-measure the VSync counter `0x801CE784` and `0x8914` after the pad is
  detected; record whether the counter still crawls before resuming
  `fix-vblank-event-dispatch`.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Sync the updated `emulator/sio0` and `emulator/memory-card` specs during archive.
- Fold the remaining `fix-card-pad-init` work into this change or close it as
  superseded.
