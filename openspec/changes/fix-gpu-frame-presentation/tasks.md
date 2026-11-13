# Tasks

## 1. GPU frame boundary

- [x] 1.1 Rename `field_ready` to `frame_ready` and set it when the scanline wraps from the last line of a field to line 0, keeping `gpu_step`'s return value tied to the VBlank transition for IRQ0. Verify with a temporary PS-EXE that sets `GP1(07)=0x042018`: a probe shows `frame_ready` set once per field while VBlank and IRQ0 stay clear.
- [x] 1.2 Clear `frame_ready` in `gpu_clear_state` and confirm a GP1 reset leaves it false until the next field wrap. Verify with the same probe after writing GP1(00).

## 2. Presentation consumers

- [x] 2.1 Make the windowed frontend loop wait on `frame_ready`, clear it, and present one frame per boundary. Verify `psx2 --exe roms/tests/PeterLemon-PSX/HelloWorld/16BPP/HelloWorld16BPP.exe` stays responsive, keeps presenting, and its frame matches `HelloWorld16BPP.png`.
- [x] 2.2 Make `machine_run_frame` wait on `frame_ready` as well. Verify in a temporary headless check that it returns within one field for a scene with out-of-range `Y2`.

## 3. Integration verification

- [x] 3.1 Build `psx2`, `psx2_test`, `psx2_test_cpu`, `psx2_test_peterlemon`, and `psx2_test_gpu`, then run `ctest --test-dir out/build/x64-windows -R psx2` and both ROM manifests. Verify 4/4 ctest, 18/18 GPU, and 29/29 PeterLemon.
- [x] 3.2 Run the windowed `CPUADD.exe` as a second check: verify the window stays responsive and the PASS result is visible instead of a frozen window. Verify `git diff -- src/v2` contains no logging or temporary diagnostics.

## Workflow follow-up

- Sync the `emulator/gpu` delta into the main spec, then archive the change.
