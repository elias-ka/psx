# Tasks

## 1. Trace the VBlank event path

- [x] 1.1 Add a bounded trace for the VBlank wrapper and event-delivery entries (`0x18BC`, `0x1B44`, `0x8005A5BC`, `0x4A1C`); verify a run captures which entries execute for a field.
- [x] 1.2 Read the `F2000003` event control block and the callback pointer at `0x800DFF40`; verify whether the target is the BIOS VBlank handler at `0x8005A5BC` or the pad/card callback at `0x4A1C`.
- [x] 1.3 Identify the root cause and record it in `design.md` or a change note; verify the conclusion is supported by the trace and by the kernel interrupt-chain documentation in `ps1_docs/kernelbios/interrupt-exception-handling.md`.
  - Root cause: not emulator dispatch. `I_STAT` bit 0 is raised every frame, `I_MASK` keeps it enabled, the CPU enters `0x80000080` once per frame, and the guest acknowledges it. The guest's own IRQ0 callback (`0x801B7654`) runs once and is never called again, so its `VSync` counter (`0x801CE784`) freezes at 1. Recorded in `conclusion.md`.

## 2. Fix the dispatch

- [ ] 2.1 ~~Implement the hardware/emulator fix selected by task 1.3~~ Not applicable: no VBlank dispatch defect was found. Revisit only if `fix-card-pad-init` shows a suppressed or missing request.
- [ ] 2.2 Verify the BIOS VBlank handler increment at `0x8005A5E0` is reached once per field and the kernel VSync counter at `0x80079D9C` advances. (Not applicable for `SCPH-102B`: the guest does not register `F2000003`, and the BIOS handler address is version-specific.)
- [ ] 2.3 Verify the pad-init loop at `0xBFC09188..0xBFC091B0` completes and Rayman reaches gameplay without `VSync: timeout`. Blocked: the poll at `0xBFC09144` waits on `0xA001B9D0..0xA001B9E0`, tracked by `fix-card-pad-init`.
- [ ] 2.4 Verify the SIO0 acknowledge fix remains intact: `I_STAT` bit-7 acknowledgement still does not complete a transfer or re-raise IRQ7.
  - Verified structurally: no SIO0 or interrupt code was changed by this investigation; the archived `2026-11-25-fix-vblank-vsync-timeout` behaviour is untouched.

## 3. Regression and documentation

- [ ] 3.1 Build `psx2`, `psx2_dbg`, `psx2_test`, `psx2_test_cpu`, and `psx2_test_peterlemon`; verify `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` passes.
- [ ] 3.2 Run `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`; verify all cases pass.
- [ ] 3.3 Document the VBlank/event trace command in `docs/agent-debugging.md`; verify the documented command runs as written.
- [ ] 3.4 Record the exact commands and responses in `openspec/changes/fix-vblank-event-dispatch/verification.md`; verify the record shows the handler entry hitting each field and the counter advancing.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Sync the updated `emulator/interrupts` spec during archive.
