# Tasks

## 1. Command table and pickup classes

- [x] 1.1 Add a fixed `CommandInfo` table (name, minimum and maximum
  parameters, pickup class) in `src/v2/cdrom.cpp` and validate every command
  against it; build `psx2 psx2_dbg` and verify the incorrect-parameter error
  byte `20h` for a bad `Setloc` count.
- [x] 1.2 Drive the pickup timer from the table's class plus the disc-present
  extra; verify with `psx2_dbg fields cdrom` that a normal command holds
  `BUSYSTS` about 1.5 ms, `Init` about 2.4 ms, and both are longer with a disc
  mounted.
- [x] 1.3 Carry the remaining pickup into a replacing command instead of
  restarting it; verify a replacement written halfway through the delay posts
  its response in the remaining time.

## 2. Drive-cause queue

- [x] 2.1 Move drive-generated causes into a separate fixed ring; verify a
  sector decoded while an acknowledge is visible does not appear in `HINTSTS`
  until that cause is cleared.
- [x] 2.2 Add a spacing timer between consecutive interrupts; verify with
  `psx2_dbg` device/IRQ traces that a command response followed by a sector
  cause is separated by at least the constant.
- [x] 2.3 Keep the newest drive cause when the ring is full and log the drop;
  verify a long unacknowledged read still delivers the latest sector.

## 3. Command replacement

- [x] 3.1 Implement the parameter-count replacement rule for a command written
  while another is latched; verify `Setloc` replacing `ReadN` acknowledges and
  `ReadN` posts nothing.
- [x] 3.2 Verify the refused direction: `ReadN` written while `Setloc` is
  latched leaves `Setloc` in place and produces the incorrect-parameter error.
- [x] 3.3 Verify a replacement does not clear a queued completion cause; the
  queued cause is still delivered after the replacement's response.

## 4. Conformance audit

- [x] 4.1 Audit every command required by `emulator/cdrom` against
  `ps1_docs/cdr/cdromdrive.md` for parameter counts, status bytes, result
  bytes, and the ACK/complete split; record the table and any deviation in
  `openspec/changes/complete-cdrom/conformance.md`.
- [x] 4.2 Fix each deviation found by the audit and record the command, before
  and after response bytes, in `verification.md`.
- [x] 4.3 Verify `HINTMSK` and `HCLRCTL` behavior with a queued drive cause: a
  masked cause stays in `HINTSTS` without asserting interrupt source 2, and a
  later `HCLRCTL` promotes it.

## 5. Debug surface

- [x] 5.1 Add the command name, remaining pickup, drive queue depth, and
  spacing timer to `debug_state_schema.inc`; verify `psx2_dbg fields cdrom`
  lists each field with a live value.
- [x] 5.2 Update `docs/debug-state.md` and the disc recipe in
  `docs/agent-debugging.md`; verify the documented commands run as written.

## 6. Integration check

- [ ] 6.1 Build `psx2`, `psx2_dbg`, `psx2_test`, `psx2_test_cpu`, and
  `psx2_test_peterlemon`; verify `ctest --test-dir out/build/x64-windows -R psx2
  --output-on-failure` passes.
- [ ] 6.2 Run `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`
  and verify every case passes.
- [ ] 6.3 Boot Rayman (Europe) from the disc image on `roms/SCPH-102B.BIN` and
  verify the BIOS load completes past the card/pad init and reaches the game's
  first rendered frame; record the trace excerpt.
- [ ] 6.4 Record the exact commands and responses in
  `openspec/changes/complete-cdrom/verification.md`.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Sync the updated `emulator/cdrom` spec during archive.
- Scope or close `investigate-cd-init-completion` against this change.
