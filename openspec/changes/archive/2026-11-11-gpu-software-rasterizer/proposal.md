# Proposal

## Why

v2's GPU only implements fill and CPU-to-VRAM upload commands. It cannot decode or
draw polygons, lines, or rectangles, so no 3D or textured content can render. The
CPU suite passes and the SDL frontend exists, making the GPU the next subsystem
needed to run real content.

This change introduces the first real rendering path: GP0 primitive decoding plus a
software rasterizer that writes primitives into 15-bit VRAM, with a golden-image
harness that validates the result against the prebuilt, bare-metal PeterLemon GPU
tests already vendored under `roms/tests/PeterLemon-PSX/GPU/`. Those tests issue
GP0 commands directly, need no BIOS, DMA, or vblank interrupt, and ship a reference
PNG per test, so they can drive the rasterizer immediately.

## What Changes

- Add a narrow primitive seam between GPU command decoding and pixel work:
  `raster.h`/`raster.cpp` expose `RasterState`, `RasterPrim`, and `raster_draw`.
  The GPU decodes GP0 words into a primitive; the rasterizer owns clipping, edge
  setup, span walking, and the per-pixel pipeline. This keeps `gpu.cpp` free of
  pixel loops and leaves room for a queued draw list later without changing the
  raster math.
- Decode the GP0 rendering command families that fill VRAM through primitives:
  polygons (`0x20`-`0x3F`) and rectangles (`0x60`-`0x7F`), in flat and Gouraud
  shading, textured and untextured, raw and modulated texture modes.
- Replace the fixed three-word GP0 parameter buffer with a 256-entry command-length
  table so quads (up to 12 parameter words) and every flag combination decode
  correctly.
- Rasterize with convex-triangle spans instead of per-pixel edge tests: reject
  primitives that violate the documented edge-length limits, clip to the drawing
  area, solve one x-interval per scanline, and run a branch-free inner loop over
  affine color and UV ramps.
- Implement the pixel pipeline semantics documented in `ps1_docs/gpu/`: 4/8/15bpp
  texture sampling with CLUT and texture window, modulation, 24-to-15-bit dithering,
  the four semi-transparency modes, and the mask bit.
- Complete the VRAM fill and transfer commands (`0x02` fill, `0x80` VRAM-to-VRAM,
  `0xA0` CPU-to-VRAM) so texture uploads, copies, and test programs work.
- Add a `psx2_test_gpu` runner and `roms/tests/gpu_tests.txt` manifest in the same
  style as the CPU harnesses: load a bare-metal GPU PS-EXE, run for an instruction
  budget, derive the displayed image from VRAM, and compare it against the test's
  checked-in PNG reference. The reference set covers polygons, clipping, dithering,
  rectangles, texture window, 4/8/15-bit textures, mask bits, and memory transfers.

Explicitly out of scope for this change:

- Line and polyline commands (`0x40`-`0x5F`); the PeterLemon `RenderLine` test is
  excluded from the default manifest.
- Display scanout: display-area presentation, interlace, and 24bpp output. GP1
  display settings are stored so the harness can locate the image, but the SDL
  frontend keeps presenting the whole VRAM.
- The JaCzekanski GPU suite under `roms/tests/JaCzekanski-ps1-tests/gpu/`: it uses
  libpsn00b DMA, timers, and vblank interrupts that psx2 does not emulate yet.
- GPU timing, GPUSTAT busy bits, the GP0 write FIFO, and DMA. Commands are decoded
  synchronously when written.
- VRAM-to-CPU readback (`0xC0`) and GPUREAD image data, which need the readback
  timing model and the JaCzekanski suite to validate.
- Texture-cache behavior, 2MB VRAM/v2-only features, and MDEC/SPU/CD-ROM work.

Reference pages: `ps1_docs/gpu/render-polygon-commands.md`,
`ps1_docs/gpu/render-rectangle-commands.md`, `ps1_docs/gpu/rendering-attributes.md`,
`ps1_docs/gpu/misc.md`, `ps1_docs/gpu/depth-ordering.md`,
`ps1_docs/gpu/memory-transfer-commands.md`, and
`ps1_docs/gpu/video-memory-vram.md`.

## Capabilities

### New Capabilities

- `emulator/gpu`: GP0 command intake and draw-state registers, VRAM transfers, and
  software rasterization of polygons and rectangles into 15-bit VRAM.
- `testing/gpu-harness`: runs GPU test PS-EXEs, derives the displayed image from
  VRAM, compares it against per-test reference images, and reports per-test and
  aggregate pass/fail.

### Modified Capabilities

None. No existing capability's requirements change. The machine and bus specs keep
their current ownership and region requirements; the GPU stays machine-owned.

## Impact

- `src/v2/gpu.h` and `src/v2/gpu.cpp`: command-length table, draw-state fields,
  primitive decoding, completed transfer commands.
- New `src/v2/raster.h` and `src/v2/raster.cpp`: primitive representation, clipping,
  span generation, texture sampling, and the pixel pipeline.
- New `src/v2/gpu_test_runner.cpp` plus `psx2_test_gpu` in `src/v2/CMakeLists.txt`.
- New `roms/tests/gpu_tests.txt` and documentation in `roms/tests/README.md`. The
  PeterLemon GPU binaries and reference PNGs are already present in the submodule,
  so the manifest points at them directly.
- `externals/stb` already provides `stb_image_write.h`; the harness adds
  `stb_image.h` to read the reference PNGs. No other dependency is added.
- Comparison happens in 5-bit channel space, because the reference PNGs expand
  5-bit colors to 8-bit and the emulator must not mistake expansion rounding for a
  rasterization difference.
- No heap allocation is added to the core. VRAM and GPU state stay in the machine's
  persistent arena, and the rasterizer allocates nothing.
