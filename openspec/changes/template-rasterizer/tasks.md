# Tasks

## 1. Plain textured span specialization

- [x] 1.1 Add the `Plain` textured span template variant and dispatch it once per span when raw modulation, semi-transparency, dithering, mask check, mask set, and tracing are all absent; verify the 19-case GPU manifest passes
- [x] 1.2 Keep effectful spans on the generic writer; verify the semi-transparency, mask, dither, and texture-window reference cases pass
- [x] 1.3 Verify the instantiation set is only the plain and generic forms on top of the existing bilinear and depth classes; record the count in the change design

## 2. Measurement

- [x] 2.1 Add `tools/bench_raster_pairs.py` with the documented floors and alternating baseline/candidate runs; verify it runs with the baseline binary on both sides and `--no-gate` prints report-only results
- [x] 2.2 Run at least five alternating pairs and verify the 4-bit, 8-bit, and 16-bit floors pass while Gouraud and solid rectangles do not regress; record the medians and spread in `design.md`

## 3. Integration

- [x] 3.1 Build `psx`, `psx_sdl`, `psx_bench`, and all test binaries in Release; run `ctest -R psx`, the GPU manifest, the CPU manifests, and the SPU manifests; verify every suite passes
- [x] 3.2 Run `openspec validate template-rasterizer --strict` and commit the rasterizer specialization separately

## Workflow follow-up

- Review the paired raster measurement, then archive the change.
- Confirm the archived GPU and build-config specs match the measured behavior.
