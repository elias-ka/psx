# Tasks

## 1. Reproduce and snapshot the first PAL fault

- [ ] 1.1 Boot `SCPH5502.BIN` with `--debug-json 0 --debug-wait` and run in bounded chunks to the first `0x8005A2F4` execution or the A0 dispatcher; record CP0 `CAUSE`/`EPC`/`BadVAddr`, the A0 table entry at `0x300`, and the stack/return addresses.
- [ ] 1.2 Disassemble the faulting word and read the BIOS source at `0xBFC422F4`; compare the relocated range `0x800468FD..0x80098000` with `0xBFC2E8FD..0xBFC80000` and record whether the bytes match.
- [ ] 1.3 Trace the caller/return path that reaches the fault and identify whether it is a corrupted function pointer, a bad jump, a relocation mismatch, or CPU exception/instruction-fetch behavior.
- [ ] 1.4 Record the root cause in `design.md` or a change note; verify the conclusion with the disassembly, memory comparison, and `ps1_docs/system/memorymap.md` / `ps1_docs/kernelbios/memory-map.md`.

## 2. Fix the PAL boot

- [ ] 2.1 Implement the confirmed CPU/bus/relocation fix; verify `cmake --build --preset x64-windows-rel --target psx2 psx2_dbg psx2_test` succeeds.
- [ ] 2.2 Verify `SCPH5502.BIN` reaches at least the BIOS shell (or the next stable boot point) without an RI/A0(40h) hang.
- [ ] 2.3 Verify Rayman (Europe) on `SCPH5502.BIN` progresses beyond the current `0xBFC0D8E8`/A0 hang; record the first new stop point.
- [ ] 2.4 Verify the NTSC `SCPH1001.BIN` boot and the existing SIO0 acknowledge behavior are unchanged.

## 3. Regression and documentation

- [ ] 3.1 Build `psx2`, `psx2_dbg`, `psx2_test`, `psx2_test_cpu`, and `psx2_test_peterlemon`; verify `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` passes.
- [ ] 3.2 Run `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`; verify all cases pass.
- [ ] 3.3 Document the PAL boot trace commands in `docs/agent-debugging.md`; verify the documented command runs as written.
- [ ] 3.4 Record the exact commands and responses in `openspec/changes/fix-pal-bios-boot/verification.md`; verify the record shows the first fault and the post-fix boot point.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Sync the updated `emulator/cpu` spec during archive.
- Revisit `fix-card-pad-init` and `fix-vblank-event-dispatch` only after the PAL BIOS reaches the NTSC-equivalent boot point.
