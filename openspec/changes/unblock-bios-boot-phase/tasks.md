# Tasks

## 1. Trace the boot-phase gate

- [ ] 1.1 Add an environment-gated trace that records the shell's per-frame path from `0x80030000`, the kernel event/scheduler entry at `0x1B80`, BIOS syscall numbers, and device reads whose value stays constant across frames. Run `psx2 --headless roms/SCPH1001.BIN` for at least 60 seconds and verify the trace names the first device register or syscall result that never changes before the SCE phase.
- [ ] 1.2 Decode the gate: identify the owning device, the exact status bit or response the shell waits on, and the documented behavior. Read the matching `ps1_docs` page, record the classification in `design.md`, and verify the classification against the trace and the disassembly.

## 2. Implement the identified device behavior

- [ ] 2.1 Add the device state as a plain struct owned by `Machine`, reset it from `machine_reset`, and verify `cmake --build --preset x64-windows-rel --target psx2_base` succeeds with no allocation outside the arena.
- [ ] 2.2 Register the documented register range on the bus and implement reads and writes with the bit layouts named after the `ps1_docs` page. Verify the boot trace shows the shell's polled value changing in the documented way.
- [ ] 2.3 Advance the device's time or event state from `machine_step` in CPU cycles and raise its interrupt source if the documented behavior requires one. Verify the boot passes the gated wait and the kernel scheduler keeps running.
- [ ] 2.4 Cite the `ps1_docs` path at each non-obvious register or timing decision, and update `design.md` with the final device, layout, and any resolved assumptions. Verify `openspec validate "unblock-bios-boot-phase" --type change --strict` passes.

## 3. Validate boot progression

- [ ] 3.1 Run `psx2 --headless roms/SCPH1001.BIN` for at least 30 seconds and capture the visible VRAM rectangle. Verify the SCE logo appears after the SONY logo, the frame counter at `0x80079D9C` keeps advancing, and the display start is updated by the shell.
- [ ] 3.2 Run the same boot unthrottled and with reduced speed and verify both present the SONY logo and then the SCE logo in the same order by emulated frame count.
- [ ] 3.3 Remove the temporary trace and verify `git diff -- src/v2` adds no logging. Run `cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_cpu psx2_test_peterlemon psx2_test_gpu`, `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`, and both ROM manifests, and verify all pass.

## Workflow follow-up

- Sync the new `emulator/boot` capability into `openspec/specs/` before archiving.
- Archive the change once the SCE-logo phase is confirmed and the project's review requirements are satisfied.
- Re-run the blocked SCE-diamond verification from `investigate-gpu-command-submission` after this change lands.
