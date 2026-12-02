# Proposal

## Why

Rasterization still runs on the emulation thread, so the CPU pays for every
textured span and every overdraw pass. The software rasterizer cannot offer
hardware MSAA, and output scaling is limited to nearest-neighbour sampling by
the renderer. The emulator should use the SDL3 GPU API for a hardware triangle
renderer while keeping the software rasterizer as the reference and fallback.

The host path already has the pieces this needs: the GPU device state is
centralized in `Gpu`, the command decoder builds compact primitives, and the
previous change removes per-word and per-pixel transfer bottlenecks.

## What Changes

- Add an SDL_GPU hardware renderer backend in a separate host library. The core
  library stays free of SDL. The windowed application defaults to `auto`, the
  CLI and tests default to software, and `--renderer software|gpu|auto` plus a
  `[video] renderer` setting select it.
- Rasterize polygons, quads, rectangles, and lines as hardware triangles with
  affine texture coordinates, flat and Gouraud colour, PS1 draw offsets,
  drawing-area scissor, interlace/DFE row rules, dithering, mask bits, the four
  semi-transparency modes, and transparent-texel discard.
- Keep VRAM in two forms:
  - a 1024x512 RGBA8 colour target with 5-bit channels expanded to 8 bits and
    the mask bit in alpha, optionally multisampled;
  - a 1024x512 raw `u16` VRAM texture that is authoritative for texture
    sampling, 15/24bpp scanout, and guest/debug readback.
  CPU transfers write both. GPU draws write the colour target. Phase
  boundaries resolve MSAA, pack the colour target back into raw VRAM, and
  refresh the texture snapshot.
- Add phase management for texture feedback, CPU transfers, fills/copies,
  readbacks, display, and mask-check draws, with dirty-tile tracking so a
  phase is only split when a sampled page was actually written.
- Add GPU presentation: an SDL_GPU swapchain, a 15/24bpp scanout shader with
  interlace and VRAM wrap, the existing 4:3 base image and integer-scaled
  letterboxing, and the Dear ImGui SDL_GPU3 backend.
- Add output scaling filters: nearest (default), bilinear, bicubic, and xBR at
  2x and 4x. Filters run in the presentation pass and do not change VRAM.
- Add MSAA 2x, 4x, and 8x on the VRAM colour target. 16x is not offered because
  SDL_GPU's sample-count enum stops at 8.
- Add GLSL shader sources compiled to SPIR-V with glslang and loaded through
  SDL_shadercross, which performs reflection and can emit DXIL/MSL. DXC is an
  optional build dependency; the first target is SPIR-V/Vulkan.
- Add a GPU mode to the golden-image harness: run the same manifests through the
  GPU backend offscreen, materialize VRAM, and compare with the existing
  exact/coverage rules.
- Keep the software rasterizer as the fallback and as the default for headless
  runs. GPU device or pipeline creation failure logs the reason and falls back.
- Materialize `gpu.vram` from the backend on demand for debug state, the debug
  server, tag dumps, and screenshots. Command tracing may force the software
  backend initially.

## Capabilities

### New Capabilities

- `platform/gpu-renderer`: the host-side rendering backend contract: selecting
  software or GPU rasterization, GPU device availability and fallback, output
  scaling filters, MSAA levels, and the rule that presentation enhancements do
  not change emulated VRAM.

### Modified Capabilities

- `emulator/gpu`: the emulated GPU can be backed by a host hardware renderer;
  the backend must preserve guest-visible VRAM and texture-sampling semantics
  within the golden-image comparison rules, and guest/debug VRAM reads must see
  the current backend contents.
- `platform/display`: whole-number scaling and letterboxing now coexist with a
  selected output filter. The nearest scaler keeps exact pixel replication;
  smoothing scalers filter within the same integer-scaled rectangle, and the
  4:3 and window rules are unchanged.
- `testing/gpu-harness`: an optional GPU-renderer mode runs the same manifest
  through the hardware backend and compares against the same references, with
  a clear skip/failure when no GPU device is available.

## Impact

- New host library `psx_gpu` (SDL3, glslang artefacts, SDL_shadercross) linked
  by `psx` and optionally by `psx_test_gpu`; `psx_core` and `psx_cli` remain
  SDL-free.
- New shaders under the GPU renderer sources; CMake shader build targets for
  GLSL to SPIR-V.
- `src/emulator/gpu.h` and `gpu.cpp` gain the renderer backend interface and
  route draws/transfers/readbacks/display through it.
- `src/app/frontend_sdl.cpp` moves from `SDL_Renderer` plus
  `imgui_impl_sdlrenderer3` to an SDL_GPU swapchain plus
  `imgui_impl_sdlgpu3`; frame publication becomes a texture plus fence.
- `src/app/main.cpp`, `src/platform/options.*`, `src/platform/settings.*`, and
  `src/app/ui.cpp` gain the renderer, filter, and MSAA settings.
- `src/tests/gpu_test_runner.cpp` gains the GPU mode; `src/tools/benchmark.cpp`
  gains GPU-path counters.
- `openspec/specs/emulator/gpu`, `platform/display`, `testing/gpu-harness`, and
  the new `platform/gpu-renderer` spec.
- Build dependencies: glslang, SDL_shadercross, SPIRV-Cross, and optionally
  DXC. The software-only build does not fetch shader tooling.

### Out of Scope

- Removing the software rasterizer.
- 16x MSAA.
- Internal resolution scaling above 1x.
- Texture filtering inside the emulated sample (already removed by the
  preceding change).
- PGXP, widescreen, or other game-specific enhancements.
- D3D12/Metal as required platforms in this change; SPIR-V/Vulkan is the first
  target, with shadercross prepared for the others.
