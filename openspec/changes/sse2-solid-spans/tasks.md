# Tasks

## 1. Solid-span fill

- [x] 1.1 Replace the flat untextured span fill with SSE2 16-byte stores plus 64/32/8-bit and scalar tails, keeping the SSE2 guard and scalar fallback; verify `psx_bench --path raster` solid rectangle improves and the GPU golden-image suite passes
- [x] 1.2 Run `ctest -R psx` and the documented Crash 3,000-field run; verify the generated pixels are unchanged and record the raster and game results in `design.md`

## Workflow follow-up

- Archive the change after the raster evidence and suites are reviewed.
