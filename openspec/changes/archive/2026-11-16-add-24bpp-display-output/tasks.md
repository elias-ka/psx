# Tasks

## 1. GPU 24bpp scanout

- [x] 1.1 Add the 24bpp branch to `gpu_display_pixel` in `src/v2/gpu.cpp` and update the header comment in `src/v2/gpu.h`, citing `ps1_docs/gpu/video-memory-vram.md`; verify `cmake --build --preset x64-windows-rel --target psx2 psx2_test_gpu` succeeds.
- [x] 1.2 Confirm 15bpp output is unchanged; verify `ctest --test-dir out/build/x64-windows -R psx2_gpu --output-on-failure` still passes.
- [x] 1.3 Remove the 24bpp warning and `warned_24bpp` from `src/v2/frontend_sdl.cpp` and `src/v2/frontend_sdl.h`; verify `cmake --build --preset x64-windows-rel --target psx2` succeeds and running `psx2 --exe roms/tests/PeterLemon-PSX/GPU/24BPP/MemoryTransfer/MemoryTransfer24BPP.exe` shows the sprite image without the warning.

## 2. Mode-aware golden-image harness

- [x] 2.1 Make `derive_image` in `src/v2/gpu_test_runner.cpp` build a `GpuDisplayArea` from the display origin and color depth and call `gpu_display_pixel`; verify `cmake --build --preset x64-windows-rel --target psx2_test_gpu` and the existing `psx2_gpu` suite still pass.
- [x] 2.2 Add `MemoryTransfer24BPP` to `roms/tests/gpu_tests.txt` with `exact` comparison; verify `psx2_test_gpu --manifest roms/tests/gpu_tests.txt MemoryTransfer24BPP` passes.

## 3. Integration and acceptance

- [x] 3.1 Build `psx2 psx2_test psx2_test_cpu psx2_test_peterlemon psx2_test_gpu` and run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`; verify all suites pass.
- [x] 3.2 Boot the SCPH1001 BIOS with `psx2` and verify the 15bpp intro still presents with no regression.
- [x] 3.3 Run `openspec validate add-24bpp-display-output --strict` and confirm the GPU and harness spec deltas match the implemented behavior.

## Workflow follow-up

- Archive the change after 24bpp acceptance and the project review requirements are satisfied.
