# Tasks

## 1. Integer presentation

- [x] 1.1 Create the renderer with integer logical presentation: after `SDL_CreateWindowAndRenderer`, call `SDL_SetRenderLogicalPresentation(renderer, output_width, output_height, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE)` and treat a failure as fatal, printing the SDL error. Verify: `cmake --build --preset x64-windows-rel --target psx2` succeeds, and a windowed run shows the picture letterboxed instead of stretched.
- [x] 1.2 Re-issue the logical presentation when the base image changes in `frontend_present` and delete the `SDL_SetWindowSize` call, so a display-mode change updates the base and leaves the window alone. Verify: run `PlaySong` windowed, resize and maximize the window, and confirm whole-pixel output with black bars; kill and restart with the window at a different size to confirm it is not resized back.

## 2. Window sizing

- [x] 2.1 Make `--scale 0` the default and mean "largest whole multiple that fits the usable desktop"; accept `0..8` in `parse_scale` and clamp an explicit scale to the desktop fit. Verify: `psx2 --help` documents `0`; launching with no `--scale` on this 2560x1440 desktop opens a 1600x1200 window (5x of 320x240); `--scale 1` opens 320x240; `--scale 8` is reduced to 5x rather than overflowing.
- [x] 2.2 Set the window minimum size to the base image and update it when the base changes. Verify: dragging the window smaller stops at 320x240 for a 320x240 base, and a 512x384 mode raises the floor to 512x384.

## 3. Acceptance

- [x] 3.1 Verify the whole-number and aspect behaviour end to end: run a 320x240 ROM and a 256x240 ROM windowed, maximize each, and confirm the picture stays at whole multiples of a 4:3 base with black bars and no uneven pixel columns. Record any SDL behaviour that differs from the design's assumptions.
- [x] 3.2 Run the full suite to confirm nothing else moved: `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`, expecting `psx2_gpu` and `psx2_spu_audio` to be unaffected.

## Workflow follow-up

- Archive the change after review, confirming `platform/display` is reflected in the main specs.
