# Tasks

## 1. GP1 info readback and GPU interrupt

- [x] 1.1 Add a GPUREAD info latch and implement `GP1(0x10)` subcommands `0x02`/`0x03`/`0x04`/`0x05`/`0x07`/`0x08`. Verified with a temporary PS-EXE: setting the draw area to (5,6), reading subcommand 3, and reading GPUREAD returned `0x1805`.
- [x] 1.2 Add interrupt source 1 and implement GP0 `0x1F` plus `GP1(0x02)` acknowledge. Verify GPUSTAT bit 24 sets and clears, and that `I_STAT` bit 1 is requested then cleared.

## 2. Draw-state correctness

- [x] 2.1 Treat the drawing area's right and bottom as inclusive in the rasterizer, with saturation at the VRAM edges and an empty result for an inverted area. Verify a primitive touching the right/bottom edge writes that pixel and the GPU manifest still passes.
- [x] 2.2 Align GP0 `0x02` fill X to 16 pixels and round the width up to a multiple of 16, drawing nothing for a zero masked size. Verify with an unaligned fill probe and the GPU manifest.
- [x] 2.3 Mirror `GP1(0x03)` into GPUSTAT bit 23 and `GP1(0x08)` into bits 16-22 without disturbing other status bits, and accept `GP1(0x09)` without changing the 1MB VRAM model. Verify the status reads after each write.

## 3. Polylines

- [x] 3.1 Add a line rasterizer applying the drawing offset and inclusive clip, and decode flat and Gouraud `0x40`-`0x5F` polylines with the `0x50005000` terminator and the 1x1 overlapping-endpoint case. Verify segments draw between consecutive vertices and the terminator returns to command state.

## 4. Validate the GPU changes

- [x] 4.1 Validate the GPU changes with sideloaded PS-EXE probes: `GP1(0x10)` readback, GP0 `0x1F` request plus `GP1(0x02)` acknowledge, inclusive draw-area clipping, GP0 `0x02` fill alignment, and flat/Gouraud/polyline rendering. Verified all expected values against VRAM and `GPUSTAT`/`I_STAT` reads.
- [x] 4.2 Run `cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_cpu psx2_test_peterlemon psx2_test_gpu`, `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`, and both ROM manifests, and verify all pass.
- [x] 4.3 Remove any temporary diagnostics and verify `git diff -- src/v2` adds no logging.

## Workflow follow-up

- Sync the `emulator/gpu` delta into the main spec before archiving.
- Archive the change when the validation and tests are verified.
