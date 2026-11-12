# Tasks

## 1. Read state and command setup

- [x] 1.1 Add the read-active, source, size, and halfword-index fields to `Gpu`; ensure a machine/GPU reset clears them. Verify `cmake --build --preset x64-windows-rel --target psx2_base` succeeds.
- [x] 1.2 Implement the `GP0(0xC0)` finalize path: decode source X/Y and width/height with the copy-size masking, start the read, set GPUSTAT RFFL, and clear IDLE. Verify `psx2` builds and `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` passes.

## 2. GPUREAD and reset behavior

- [x] 2.1 Implement GP0-offset reads in `gpu_read`: return two VRAM halfwords per 32-bit word, low first, scan row-major, wrap each axis, and use a padding halfword for odd counts. Verify `psx2` builds.
- [x] 2.2 Clear RFFL and restore IDLE after the final data word, and abort a pending read on GP1(00)/GP1(01). Verify `psx2` builds and the existing `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` suite passes.

## 3. Integration verification

- [x] 3.1 After 12–20 seconds the shell left the RFFL poll at `0x800509AC`..`0x800509BC`, `read_active` was zero, GPUSTAT bit 27 was clear, and the read state showed `x=0 y=0 w=16 h=1 idx=16`. The new hot PC is the GPU queue/status loop at `0x80050E48`..`0x80050E94`.
- [x] 3.2 Run the full build and test set: `cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_cpu psx2_test_peterlemon psx2_test_gpu`, then `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`; also run `psx2_test_gpu --manifest roms/tests/gpu_tests.txt`. All 4 ctest entries and all 18 GPU golden tests passed.
- [x] 3.3 Updated `design.md` with the observed post-readback GPU queue/status wait at `0x80050E48`. The odd-halfword padding, 16-bit read limitation, and DMA readback assumptions were not contradicted by the BIOS run.

## Workflow follow-up

- Archive the change after the BIOS-progress checkpoint is reviewed and the project's review requirements are satisfied.
