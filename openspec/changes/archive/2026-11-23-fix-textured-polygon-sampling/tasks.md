# Tasks

## 1. Baseline

- [x] 1.1 Build the v2 targets (`cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_gpu`) and verify the build succeeds.
- [x] 1.2 Run `psx2_test_gpu --dump <tmpdir>` and record the structure diff (drawn/not-drawn mask) for `RenderTexturePolygon15BPP`, `RenderTexturePolygonCLUT4BPP`, `RenderPolygon16BPP`, and the rectangle tests against their reference PNGs; verify the baseline is 751 / 751 / 0 / 0 as recorded in `design.md`.

## 2. Texture sampling point

- [x] 2.1 Seed the textured span's `u`/`v` at the pixel position instead of the pixel centre (a pixel-position variant of the current plane evaluation, used only by the textured path) and verify `psx2_test_gpu` still passes.
- [x] 2.2 Re-run the 1.2 structure diff and verify `RenderTexturePolygon*` drops from 751 to near zero, in particular that the 16-pixel runs at `y = 79`, `x = 56..71` and `x = 152..167` are gone.
- [x] 2.3 Cite the hardware evidence next to the new evaluation point in `src/v2/raster.cpp` (which reference test pins it, and that `ps1_docs` does not state the sampling point) and verify the comment names the exact test.

## 3. Texture stepping precision

- [x] 3.1 Carry the u/v gradients in 16.16 and sample with `>> 16`, leaving colour gradients in 8.8, and verify `psx2_test_gpu` passes.
- [x] 3.2 Confirm the wider accumulator cannot overflow for the steepest polygon the rasterizer accepts (edge limits 1023 x 511, s64 intermediate before narrowing) and verify by rendering a near-degenerate sliver (for example vertices (0,0), (1023,1), (1023,2)) without garbage output.
- [x] 3.3 Re-run the 1.2 structure diff after the precision change and verify the textured-polygon mismatches stay at the post-2.2 level rather than regressing.

## 4. Shading across skipped texels

- [x] 4.1 Advance the Gouraud colour ramp on every pixel of a textured span, including pixels whose texel is zero, and verify `psx2_test_gpu` passes.
- [x] 4.2 Verify with a Gouraud textured polygon that spans a zero texel that the pixels after the gap use the colours they would have without the gap (compare the rendered colour ramp on either side of the gap).

## 5. Command-stream diagnostics

- [x] 5.1 Add an opt-in GP0 trace that logs one line per drawing or transfer command (field index, primitive ordinal, opcode, parameter words) and verify the file is written when the option is given and that nothing is written without it.
- [x] 5.2 Add optional per-pixel writer tags to the rasterizer (a `u16` ordinal per written pixel, allocated only when tracing) and verify a tagged frame's ordinal for a known pixel maps to the command logged for that pixel.
- [x] 5.3 Dump the tag buffer for one chosen field to a raw `u16` file from a headless run and verify the dump matches the displayed frame's geometry.

## 6. Stray-pixel root cause

- [x] 6.1 Run the trace against Crash Bandicoot until the attract-mode beach scene, dump a tagged frame, and identify the command ordinal behind the pure-green (`0/255/0`) and near-black dots plus the one-pixel black lines; record the packet fields that explain them.
- [x] 6.2 Fix the cause identified in 6.1 in `src/v2` and verify the affected dots and lines are gone from a beach-level capture while the hardware reference suite stays at its post-2.2 level.
- [x] 6.3 Add or update the GPU spec delta requirement that the 6.2 fix establishes, and verify `openspec validate --strict` still passes for the change.

## 7. Integration

- [x] 7.1 Run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` and verify all tests pass.
- [x] 7.2 Run `psx2 --cd "<Crash Bandicoot (USA).cue>" --exe SCUS_949.00.exe roms/SCPH1001.BIN`, capture 320x240 frames of the title logo, the intro cinematic, and the beach level, and verify the isolated near-black and pure-green pixels are gone while the frame is otherwise unchanged. Measured: intro field 6501 holes 9 -> 3 (the 3 are a one-pixel mesh gap between two triangles), level field 4201 has 0 isolated black and 0 isolated green.
- [x] 7.3 Verify the same captures show no new texture shift on the sand, cliffs, or logo (compare against the pre-change captures from 1.1/7.2) and that the trace options are inert unless requested.

## Workflow follow-up

- Review the delta spec against the implemented behaviour, then archive the change.




## 8. Polygon coverage

- [x] 8.1 Replace the per-scanline span bounds with a per-pixel test against the three edge functions and the hardware top-left rule, so shared edges are covered exactly once; verify `psx2_test_gpu` and `ctest -R psx2` pass and that the intro frame (field 6501) has zero isolated unwritten pixels.
- [x] 8.2 Verify the beach attract frame (field 4400) has no unwritten pixels and that the sand shows no black dots; record that the shipped reference captures under-fill the lower-right edge by one column, which the coverage suite tolerates as boundary pixels.
- [x] 8.3 Record the coverage decision, the measured hole counts, and the reference deviation in `design.md`.
