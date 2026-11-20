# Tasks

## 1. GPU display rectangle

- [x] 1.1 In `src/v2/gpu.cpp`, shift the `gpu_display_area()` height left by one when `display_mode` bit 5 (vertical interlace) is set, clamp the result to the VRAM height, and cite `ps1_docs/gpu/display-control-commands-gp1.md` and `ps1_docs/gpu/status-register.md` in the comment. Verify `cmake --build --preset x64-windows-rel --target psx2` succeeds.
- [x] 1.2 Run the 24BPP golden test (`./out/build/x64-windows/src/v2/psx2_test_gpu --manifest roms/tests/gpu_tests.txt MemoryTransfer24BPP`) to confirm the shared 24bpp scanout still passes with the new height derivation.

## 2. SCE splash verification

- [x] 2.1 Run `./out/build/x64-windows/src/v2/psx2 roms/SCPH1001.BIN` and capture the window during the SCE logo. Verify the picture now shows the full diamond (both halves and the S notch), the SONY wordmark at the reference proportions, and `COMPUTER ENTERTAINMENT`, with a stable gray background and no window resize. Record the capture path.
- [x] 2.2 If the lower half is missing, duplicated, or otherwise wrong, record the exact symptom and stop before changing the GPU further. Confirm the design's shell/boot limitation is noted; do not add an intro-specific workaround.
- [x] 2.3 Re-run the windowed boot and verify the logo does not flicker or alternate between halves, and that the presented base image is 640x480 rather than a stretched 640x240 slice.

Verification: the full 640x480 frame was captured at `C:\Users\Elias\AppData\Local\Temp\opencode\sce_480i.png`. Two captures 1.5 s apart were pixel-identical (0 of 307200 pixels differ), so the logo is stable, the lower half is present, and no intro-specific workaround was needed.

## 3. Regressions

- [x] 3.1 Run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` and `./out/build/x64-windows/src/v2/psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`. Verify all checks pass.
- [x] 3.2 Run `./out/build/x64-windows/src/v2/psx2_test_gpu --manifest roms/tests/gpu_tests.txt` and verify all GPU golden images pass, including the 240p and 24bpp entries.
- [x] 3.3 Run `./out/build/x64-windows/src/v2/psx2 --headless roms/SCPH1001.BIN` for a few seconds and verify the boot still reaches the sideload hook without a fault.

## Workflow follow-up

- Archive the change after review; the archive syncs `specs/emulator/gpu/spec.md` into `openspec/specs/emulator/gpu/spec.md`.
