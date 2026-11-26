# Tasks

## 1. Trace the card/pad init loop

- [x] 1.1 Break at `0xBFC09144` and `0xBFC09188`, read `ra`/arguments, and identify the calling BIOS function and the status word the loop expects.
- [x] 1.2 Trace SIO0 writes/status reads for address `81h` on both ports; verify the inserted card and empty slot produce the documented `/ACK` behavior and inspect the memory-card phase state.
- [x] 1.3 Identify the root cause and record it in `design.md` or a change note; verify the conclusion is supported by the trace and `ps1_docs/kernelbios/memory-card-functions.md` plus `ps1_docs/sio/controllersandmemorycards/memory-card-read-write-commands.md`.

## 2. Fix the initialization

- [x] 2.1 Implement the confirmed card/SIO0 fix; verify `cmake --build --preset x64-windows-rel --target psx2 psx2_dbg psx2_test` succeeds.
- [x] 2.2 Verify the `0xA001B9D0..0xA001B9EF` status words advance and the loop at `0xBFC09144..0xBFC091B0` completes; Rayman should reach its VBlank setup.
- [x] 2.3 Verify existing formatted-card behavior: sector read, write, ID, and bad-checksum paths still pass their tests.
- [x] 2.4 Verify the SIO0 acknowledge fix remains intact: an `I_STAT` bit-7 acknowledgement does not complete the transfer or cancel a pending controller request; the request stays sticky until CTRL.4.

## 3. Regression and documentation

- [x] 3.1 Build `psx2`, `psx2_dbg`, `psx2_test`, `psx2_test_cpu`, and `psx2_test_peterlemon`; verify `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` passes.
- [x] 3.2 Run `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`; verify all cases pass.
- [x] 3.3 Document the card/init trace command in `docs/agent-debugging.md`; verify the documented command runs as written.
- [x] 3.4 Record the exact commands and responses in `openspec/changes/fix-card-pad-init/verification.md`; verify the record shows the init loop completing and Rayman reaching VBlank setup.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Sync the updated `emulator/memory-card` spec during archive.
- Resume `fix-vblank-event-dispatch` once this change reaches VBlank setup.
