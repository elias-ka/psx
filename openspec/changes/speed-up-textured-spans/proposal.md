# Proposal

## Why

With the JIT on, the software rasterizer is the largest non-CPU subsystem in
Crash Bandicoot (22% of attributed time) and Symphony of the Night (38%). The
raster benchmark showed textured spans at only 105-121 Mpx/s for 4bpp and
16bpp, far below the 12.7 Gpx/s solid-fill path.

A game-side profile shows the hot case is plain, flat, 8bpp textured spans:

| Game | 8bpp textured pixels | Plain | Flat | Texture window | Avg span |
| --- | ---: | ---: | ---: | ---: | ---: |
| Crash | 86.7M | 96.5% | 98% | 45% | 16.3 px |
| SotN | 168.8M | 100% | 100% | 0% | 128.0 px |
| Rayman | 0.43M | 0% | 100% | 0% | 12.3 px |

The current span writer still evaluates `p.flat ? r : clamp(r >> 8)` and
advances the color ramp for every pixel, and applies the texture-window mask
even when the window is disabled.

## What Changes

- Specialize the textured span writer on flat color: hoist the constant
  modulation color out of the loop and skip the per-pixel color ramp.
- Specialize the span writer on texture-window use: skip the mask/offset
  operations when the window is disabled.
- Add flat 4bpp, 8bpp, and 16bpp cases to `psx_bench --path raster` so the
  dominant game path is measured directly.

This is an internal rasterizer optimization with no guest-visible behavior
change; the change uses `skip_specs: true`.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- None. Texture sample values, wrapping, modulation, dither, semi-transparency,
  masks, tags, and framebuffer pixels are unchanged.

## Impact

- `src/emulator/raster.cpp`: textured span sampling and dispatch.
- `src/tools/benchmark.cpp`: flat textured raster cases.
- Verification: the GPU golden-image suite (including texture-window cases)
  and `ctest -R psx`.
