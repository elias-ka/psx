# Proposal

## Why

Flat untextured spans (HUD panels, clear fills, solid rectangles) were written
two pixels at a time through a 32-bit copy. The raster benchmark measured about
435 Mpx/s for a 320x240 solid rectangle, far below the host's store bandwidth
and a visible cost in scenes with large solid areas.

## What Changes

- The flat untextured span fast path fills sixteen bytes per store with SSE2,
  then finishes with 64-bit, 32-bit, and single-pixel tails.
- The generated pixels are identical; only the store width changes.
- A scalar fallback remains for hosts without SSE2.

This is an internal rasterizer optimization with no guest-visible behavior
change; the change uses `skip_specs: true`.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- None. Pixel values, masking, tags, and span bounds are unchanged.

## Impact

- `src/emulator/raster.cpp`: the flat untextured span loop.
- `psx_bench --path raster` and the GPU golden-image suite are the verification
  surface.
