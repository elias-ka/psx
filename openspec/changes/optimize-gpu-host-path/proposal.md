# Proposal

## Why

The next change moves rasterization to a hardware SDL_GPU backend. That leaves
the host-side GPU path responsible for command decoding, VRAM transfers,
readbacks, status, and display, and the current `gpu.cpp` is written as a
synchronous software pixel engine. Per-word integer divisions, per-pixel
transfer loops, a status recompute on every GP0 word, and a zeroed draw-state
snapshot per primitive will become the frame-time bottleneck once triangles no
longer run on the CPU.

The in-VRAM bilinear filter is removed in the same change. It is a presentation
feature implemented inside the software rasterizer, it costs roughly a third of
a textured frame, and the GPU renderer will provide output filtering instead.

## What Changes

- Replace the upload and readback cursor arithmetic (`%`/`/` per word) with
  incrementing x/y cursors and cached transfer counts.
- Add row-wise upload, fill, and copy paths so texture and FMV uploads stop
  doing per-pixel mask, wrap, and tag work.
- Add a direct GP0 entry point for DMA. Block and linked-list transfers skip
  the generic bus dispatch and trace checks when tracing and the debug tracer
  are off.
- Compute GPUSTAT ready, DREQ, and RFFL bits from live state when GPUSTAT is
  read, instead of rewriting `status` after every command and data word.
- Cache the draw state and primitive mode resolution between GP0(E1h)..GP0(E6h)
  writes, and stop zero-initializing the full `RasterPrim` and `RasterState`
  for each primitive.
- Cache the line half-cycle and field-length values used by `gpu_step` and
  `gpu_next_event_cycles`, with an early-out when no scanline is due.
- Specialize transfer, fill, copy, and read loops on the mask, tag, and
  pixel-tag cases instead of branching per pixel.
- **BREAKING (host option):** remove the in-VRAM bilinear texture filter, its
  `[video] bilinear` setting, its UI toggle, and the four-tap rasterizer
  variant. The emulated frame buffer will always sample one texel.
- Add GPU host counters (command words, primitives, uploaded/filled/copied/read
  pixels, phase flushes) and a transfer benchmark to `psx_bench`, so the
  remaining CPU cost is measured rather than guessed.
- Keep the software rasterizer as the reference and fallback; nearest sampling
  output must not change.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- `emulator/gpu`: remove the selectable in-VRAM texture filtering requirements;
  the GPU always samples exactly one texel. The host-side filter option and its
  presentation-choice requirement are withdrawn. Nearest-sampling output for
  existing textures is unchanged.
- `platform/app-shell`: the immediate presentation-settings example no longer
  names the removed bilinear filter toggle. The remaining settings keep their
  existing live-apply behavior.

## Impact

- Affected code: `src/emulator/gpu.h`, `src/emulator/gpu.cpp`,
  `src/emulator/raster.h`, `src/emulator/raster.cpp`,
  `src/emulator/dma.cpp`, `src/emulator/machine.cpp`,
  `src/platform/options.h`, `src/platform/settings.cpp`, `src/app/ui.cpp`,
  `src/tools/benchmark.cpp`.
- Affected specs: `openspec/specs/emulator/gpu/spec.md`.
- No new dependencies. No SDL GPU or shader work in this change.
- `psx_test_gpu` and the software raster output remain the correctness gate.

### Out of Scope

- The SDL_GPU hardware rasterizer, shader toolchain, MSAA, output scaling
  filters, and GPU presentation. Those belong to the follow-up renderer change.
- Any change to command timing, VRAM-visible behavior, or golden-image results.
