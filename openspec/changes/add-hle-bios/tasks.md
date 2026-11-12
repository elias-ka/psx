# Tasks

## 1. HLE dispatch and PS-EXE boot

- [ ] 1.1 Add `HleBios` state to `Machine`, reset it with the machine, and dispatch `0xA0`/`0xB0`/`0xC0` calls to C++ services that return to `ra` with `v0`. Verify `cmake --build --preset x64-windows-rel --target psx2_base` succeeds and a PS-EXE entry point executes without a BIOS fetch.
- [ ] 1.2 Wire the no-BIOS `--exe` path and make the CPU harness use HLE when no BIOS is supplied while still rejecting an invalid supplied image. Verify a PeterLemon CPU test runs with no BIOS path.

## 2. HLE services

- [ ] 2.1 Implement TTY output (`putchar`, `puts`, subset `printf`), cache flush, string/memory helpers, and program exit. Verify the PeterLemon manifest passes with the HLE BIOS.
- [ ] 2.2 Implement `InitHeap`/`malloc`/`free` over a guest bump allocator and reject allocation before initialization. Verify the heap path with a PS-EXE that allocates after `InitHeap`, or record that the available test set does not exercise it.
- [ ] 2.3 Implement the VBlank event and blocking wait plus the GPU wrapper calls. Verify the GPU manifest passes with the HLE BIOS and a VSync-waiting program resumes after at least one field.
- [ ] 2.4 Report unsupported BIOS calls with vector, function id, and arguments, then halt the machine. Verify an unsupported call stops the run with the diagnostic instead of continuing into zeroed memory.

## 3. Validation

- [ ] 3.1 Run the CPU and GPU manifests with no BIOS image and verify every test passes.
- [ ] 3.2 Boot a game or homebrew PS-EXE with `--exe` and no BIOS and verify it reaches its first rendered frame. If no suitable image is available, record the missing asset and validate with the test PS-EXEs instead.
- [ ] 3.3 Run `cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_cpu psx2_test_peterlemon psx2_test_gpu`, `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`, and both manifests, and verify all pass.

## Workflow follow-up

- Sync the `emulator/hle-bios` capability and the `testing/cpu-harness` delta before archiving.
- `unblock-bios-boot-phase` is superseded by this direction; discard or archive it once HLE boot is validated.
