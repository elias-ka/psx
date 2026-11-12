# Tasks

## 1. GPU display-area derivation

- [x] 1.1 Add `GpuDisplayArea` and a `gpu_display_area` helper: derive start from `GP1(05)`, width from `GP1(06)`/`GP1(08)`, height from `GP1(07)`, and report display enable and 24bpp mode. Verify `cmake --build --preset x64-windows-rel --target psx2_base` succeeds.
- [x] 1.2 Add the 15bpp display-pixel mapping and display-off/wrap behavior used by the frontend, with a fallback when the horizontal range is unusable. Verify `psx2` builds and `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` passes.

## 2. Frontend display presentation

- [x] 2.1 Change the frontend API to take `Gpu const*`, convert only the active display rectangle into a contiguous RGBA buffer, and present it at the existing VBlank boundary. Verify `psx2` builds.
- [x] 2.2 Add the 4:3 output sizing rule (`output_width = max(source_width, source_height * 4 / 3)`), window resizing on display-mode changes, `--scale`/desktop-fit handling, and black output when the display is disabled. Verify `psx2` builds and the headless path still boots.

## 3. Integration verification

- [x] 3.1 Run the headless BIOS and sample the GPU display state; confirm the BIOS boot display is 640x239 at VRAM `(0, 241)`, enabled, 15bpp. Verify the helper values match and run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`.
- [x] 3.2 Run the windowed BIOS for at least 5 seconds and visually confirm the boot screen is cropped to the console display and presented at 4:3 rather than as the full 1024x512 VRAM. Record the manual result.
- [x] 3.3 Run the full build and test set: `cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_cpu psx2_test_peterlemon psx2_test_gpu`, then `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`; run `psx2_test_gpu --manifest roms/tests/gpu_tests.txt`. Confirm all pass.
- [x] 3.4 Compare the observed result with the design's 4:3, width-fallback, 24bpp, and 480i assumptions. Update `design.md` and this task list if a deviation is needed.

## Workflow follow-up

- Archive the change after the display-output checkpoint is reviewed and the project's review requirements are satisfied.
