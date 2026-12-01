# Proposal

## Why

The rasterizer's textured span writer already specializes texture depth and
bilinear sampling at compile time, but every pixel still tests span-wide flags
that never change inside the span: raw modulation, semi-transparency, dithering,
mask check, mask set, and tracing. The synthetic raster benchmark shows the
textured paths are the largest remaining interpreter-independent cost.

## What Changes

- Add a compile-time `Plain` variant of the textured span writer for the common
  span shape with no semi-transparency, dithering, mask check, mask set, tracing,
  or raw modulation.
- Dispatch to the plain variant once per span when those flags are absent; keep
  every effectful span on the existing generic writer.
- Keep the specialization bounded: the plain and generic forms are the only new
  span variants, on top of the existing bilinear and depth classes. There is no
  template instantiation per primitive or per flag combination.
- Extend the raster benchmark contract with paired throughput floors for the
  4-bit, 8-bit, and 16-bit textured workloads.

Out of scope: changing pixel rules, texture sampling, blending math, dithering,
mask semantics, primitive setup, clipping, or line rendering. Hardware behavior
remains defined by `ps1_docs/gpu/` and the existing `emulator/gpu` requirements.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- `emulator/gpu`: plain textured spans must render identical pixels through the
  bounded specialized path.
- `platform/build-config`: the raster benchmark must report Mpx/s and meet the
  paired specialization floors.

## Impact

- `src/emulator/raster.cpp`: one additional textured span template variant and
  its dispatch.
- `src/tools/benchmark.cpp`: no workload change; the existing `--path raster`
  cases provide the measurement.
- `openspec/specs/emulator/gpu/spec.md` and
  `openspec/specs/platform/build-config/spec.md`: requirement and floor updates.
- No new dependencies, memory layout changes, or CLI changes.
