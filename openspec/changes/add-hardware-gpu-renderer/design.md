# Design

## Context

See `proposal.md` for motivation and the four spec deltas for the behavior
contract. The preceding `optimize-gpu-host-path` change is the prerequisite: it
removes the per-word transfer divides, the per-word GPUSTAT rewrite, and the
in-VRAM bilinear filter, and it adds the counters and benchmark this change
uses.

Current state that shapes the design:

- `Gpu` owns a `u16* vram` shadow and draws synchronously through
  `raster_draw`/`raster_draw_line`. `RasterPrim` and `RasterState` are the
  decoder-to-rasterizer seam.
- The windowed frontend captures an ARGB frame on the worker thread and uploads
  it to an `SDL_Texture` on the main thread. ImGui uses
  `imgui_impl_sdlrenderer3`.
- SDL 3.4.20 is the pinned dependency. `SDL_GPUSampleCount` stops at 8,
  fragment storage textures are read-only, and SPIR-V is the Vulkan shader
  format. SDL_shadercross consumes SPIR-V or HLSL, not GLSL.

Hardware references:

- `ps1_docs/gpu/render-polygon-commands.md`, `render-rectangle-commands.md`,
  and `render-line-commands.md` for primitive fields and packet order.
- `ps1_docs/gpu/rendering-attributes.md` for tpage, texture window, offsets,
  semi-transparency, and mask bits.
- `ps1_docs/gpu/memory-transfer-commands.md` for upload, fill, copy, and
  readback sizes and wrapping.
- `ps1_docs/gpu/video-memory-vram.md` for the 15-bit layout, mask bit, 24bpp
  scanout, and display wrapping.
- `ps1_docs/gpu/display-control-commands-gp1.md` for the display rectangle.

## Goals / Non-Goals

**Goals:**

- Hardware triangle rasterization with affine texture mapping and the PS1
  pixel rules that are still visible at native resolution.
- A canonical raw VRAM sidecar that keeps 4bpp/8bpp packed texture data,
  15/24bpp scanout, and guest readbacks correct without a general texture
  cache.
- Phase-based texture feedback so render-to-texture and dynamic textures work.
- GPU presentation with MSAA 2/4/8 and nearest/bilinear/bicubic/xBR output.
- A clean software fallback and a GPU mode for the golden-image harness.

**Non-Goals:**

- Bit-exact parity with `raster.cpp`. The software renderer stays the reference
  and the fallback.
- Replacing SDL_Renderer for any other part of the host before the GPU path is
  ready; the presentation switch lands as one slice.
- Internal resolution scaling, 16x MSAA, texture filtering inside the emulated
  sample, or PGXP.

## Decisions

### D1. A separate `psx_gpu` host library behind a core interface

`psx_core` gains a small renderer contract, declared in `gpu.h` and containing
no SDL types:

```
struct GpuRenderState { ... };   // tpage, tex window, area, mask, dither,
                                 // interlace/field, semi mode
struct GpuRenderPrim { ... };    // kind, flags, vertices, clut, tpage, size

struct GpuRenderer {
    void (*draw)(void* ctx, GpuRenderState const* state, GpuRenderPrim const* prim);
    void (*draw_line)(void* ctx, GpuRenderState const* state, ...);
    void (*upload)(void* ctx, u32 x, u32 y, u32 w, u32 h, u16 const* pixels, u32 pitch);
    void (*fill)(void* ctx, u32 x, u32 y, u32 w, u32 h, u16 color);
    void (*copy)(void* ctx, u32 sx, u32 sy, u32 dx, u32 dy, u32 w, u32 h);
    bool (*read)(void* ctx, u32 x, u32 y, u32 w, u32 h, u16* out);
    void (*flush)(void* ctx);
    void (*sync_vram)(void* ctx);
};
```

`Gpu` holds `GpuRenderer const* renderer` and `void* renderer_ctx`. A null
renderer means the software path, which keeps calling `raster.cpp` directly.

The `psx_gpu` library implements this contract with SDL_GPU. It is linked by
`psx` and optionally by `psx_test_gpu`; `psx_core` and `psx_cli` do not link
SDL. Alternative considered: putting SDL_GPU types in `gpu.h`. Rejected
because the build-config spec requires the core to link without SDL and the
headless CLI to stay GPU-free.

### D2. Two VRAM representations

```
color target  1024x512 RGBA8, optionally MSAA:
              R/G/B = 5-bit channel expanded to 8 bits (v << 3)
              A     = mask bit (0 or 255)

raw VRAM      1024x512 R16_UINT:
              bit 15 = mask, bits 0-14 = BGR555
              canonical for texture sampling, display, and readback
```

The color target is chosen over `B5G5R5A1_UNORM` because RGBA8 has universal
blend and MSAA support on the supported backends. The expansion is lossless
when packed back (`v = channel >> 3`), so undrawn pixels round-trip exactly.
That property is what keeps packed 4bpp/8bpp texture data intact when the pack
pass rewrites the whole VRAM: a packed halfword is just a 15-bit value whose
bits are split into channels and merged again. A pixel the GPU actually writes
is intentionally replaced by its new 15-bit colour.

CPU uploads and fills update both representations. GPU draws update only the
colour target. At a phase boundary the renderer resolves MSAA (if enabled),
packs the colour target into raw VRAM, and refreshes the texture snapshot. The
display, texture sampling, and readback always use raw.

Alternative considered: rendering directly into `R16_UINT`. Rejected because
fixed-function blending cannot operate on the packed 5-bit channels and
fragment shaders cannot read-write the destination in SDL_GPU.

### D3. Hardware primitive pipeline

Each primitive becomes one or two hardware triangles (quads split 1-2-3 and
2-3-4, rectangles two triangles). Vertex positions are mapped from PS1 screen
space to clip space with the drawing offset and drawing area scissor. Colours
and texture coordinates use `noperspective` interpolation so texture mapping
stays affine, as on the PS1.

The fragment shader receives a compact state record:

- flat or Gouraud colour, textured/untextured, raw modulation;
- tpage page base and depth, CLUT, texture window;
- semi mode, mask set/check, dither enable;
- DFE/interlace row-skip bits and the field bit;
- drawing area handled by the scissor.

Texture sampling reads the raw `usampler2D`:

```
u = window(u); v = window(v)
4bpp:  word = raw[v][u >> 2]; idx = (word >> ((u & 3) * 4)) & 0xF;
       texel = raw[clut.y][clut.x + idx]
8bpp:  word = raw[v][u >> 1]; idx = (word >> ((u & 1) * 8)) & 0xFF;
       texel = raw[clut.y][clut.x + idx]
15bpp: texel = raw[v][u]
```

`u` and `v` wrap per axis; the texture window is the mask/offset pair from
`ps1_docs/gpu/rendering-attributes.md`. A zero texel discards the fragment.
Dithering uses the documented 4x4 table at native `x`/`y`; it is applied before
the 5-bit output choice.

Blending uses fixed-function states, with constant factors rather than the
alpha channel because alpha carries the mask bit:

- mode 0: `0.5 * src + 0.5 * dst`;
- mode 1: `src + dst` saturated;
- mode 2: reverse subtract `dst - src`;
- mode 3: `dst + 0.25 * src`.

Untextured semi primitives use the matching blend state directly. Textured
semi primitives are split into an opaque draw (texels with bit 15 clear) and a
semi draw (bit 15 set). The shader discards the other class, so the split
changes draw count, not pixels. This is needed because PS1 applies blending per
texel, while fixed-function blending cannot branch on a texel bit. The alpha
blend factors are `ONE`/`ZERO` so the mask bit in alpha is replaced rather than
blended.

Blends accumulate in 8-bit within a phase and quantize to 5-bit at the pack.
The PS1 quantizes after each primitive, so stacked semi-transparent pixels are
the main visual approximation of this design.

The mask bit is written to alpha and mirrored into stencil. Mask-set draws
write stencil 1. Mask-check draws test stencil 1 and skip the write. A
mask-check draw forces a phase boundary first, then rebuilds stencil from raw
so a mask bit that came from a texel rather than mask-set is also honored.

### D4. Phase model and texture feedback

A phase is a run of GPU draws that may assume raw VRAM is frozen. The colour
target accumulates writes; raw is refreshed only at a phase boundary. This is
what makes render-to-texture correct without a per-texture cache.

Phase boundaries:

- a textured primitive whose sample footprint intersects a VRAM tile written by
  an earlier draw in the same phase;
- a CPU upload, fill, or copy;
- a guest VRAM readback or debug sync;
- a mask-check draw that needs stencil rebuilt from raw;
- display at the end of a field;
- a full primitive/staging buffer;
- the end of the field.

Dirty tracking is a 32x16 bitmap of 32x32 tiles. Draw bounds mark tiles. For a
textured primitive the CPU computes a conservative sample footprint from the
primitive's UV plane, texture page, CLUT, and texture window, then tests it
against the dirty tiles. If the footprint is dirty, the phase flushes before
the primitive is queued. The footprint is conservative by design; false
positives cost a phase, false negatives would break texture feedback.

At a boundary:

1. end the render pass;
2. resolve MSAA into a single-sample RGBA8 texture if needed;
3. run the pack compute shader (RGBA8 -> `R16_UINT`), which also writes the
   mask bit into bit 15;
4. start the next render pass.

The pack is one 1024x512 dispatch per phase. At PS1 resolutions this is small
compared with the draw work. A full texture cache would avoid the pack but is
much more code and is not needed while the sidecar keeps packed formats.

### D5. Transfers and readback

- **Upload**: the decoder hands rows to the backend. The backend uploads the
  raw `u16` rows once, then runs a small convert pass (raw -> colour target) or
  uploads the expanded RGBA8 rows as a second transfer. The convert path is
  preferred; it keeps one CPU conversion and one upload. If the colour target
  cannot be storage-written on a backend, the second upload is the fallback.
- **Fill**: a solid render pass into the colour target with the draw-area and
  DFE row rules; raw is refreshed at the next phase boundary.
- **Copy**: a non-overlapping copy uses a copy pass on raw and a convert pass
  for colour. Overlapping copies use a temporary raw texture so the forward
  row-major order from `ps1_docs/gpu/memory-transfer-commands.md` is preserved.
- **Readback**: flush the phase, resolve, pack, download raw into a transfer
  buffer, wait on the fence, then serve GPUREAD from the staging copy. This is
  a synchronous stall but matches the synchronous guest read; games read VRAM
  rarely.
- **`gpu.vram` shadow**: the CPU shadow is filled from raw on demand for debug
  state, the debug server, screenshots, and tests. Debug writes to the shadow
  are uploaded to raw and the colour target. Traced runs force software so
  pixel tags remain exact.

### D6. Presentation and threading

The SDL_GPU device and window are created on the main thread. The emulation
worker records and submits render command buffers; the main thread acquires the
swapchain, waits on the published frame fence, and records the display and
ImGui passes.

```
worker: GP0 -> phases -> display pass -> publish texture + fence
                                            |
main:   wait fence -> acquire swapchain -> filter/scaler + ImGui -> submit
```

The publish path is a ring of 2-3 display textures. A texture is reusable only
after its fence signals, so a slow presenter backpressures the worker instead
of overwriting a bound texture. The worker never touches the swapchain.

The display pass reads raw and writes a native-resolution display texture using
the 15/24bpp scanout rules, interlace doubling, and per-axis wrapping from
`ps1_docs/gpu/video-memory-vram.md`. The main pass maps that texture into the
4:3 base image, applies the selected output scaler, and letterboxes with the
existing integer-scale rules.

Output scalers:

- nearest: point sample; the default and the pixel-grid baseline;
- bilinear: hardware linear sampler;
- bicubic: 4x4 Catmull-Rom in a fragment shader;
- xBR: a 2x or 4x edge-directed pass on the native display texture, then a
  nearest fit into the base rectangle. xBR is not a sampler and needs its
  integer intermediate.

ImGui moves to `imgui_impl_sdlgpu3`. The shell keeps drawing in window
coordinates, outside the integer-scaled game rectangle.

### D7. MSAA

The colour target, depth/stencil target, and any resolve target use the
selected sample count (2, 4, or 8). SDL_GPU's sample-count enum stops at 8, so
16x is not exposed. MSAA defaults off.

MSAA applies at the emulated render target, not at the output scaler. Geometry
edges and primitive coverage are antialiased; the resolved result is packed
into raw VRAM. That means an enabled AA setting is visible to texture feedback
and readback at edge pixels, which is acceptable for a visual enhancement and
is why AA defaults off for golden runs. Changing the AA level drains the
current field, recreates the targets and pipelines, and resumes at the next
field.

### D8. Shader toolchain

Shaders are written in GLSL. The build compiles each stage to SPIR-V with
glslang and embeds the bytecode in the binary. At startup the renderer calls
SDL_shadercross to reflect the SPIR-V resource counts and create the
`SDL_GPUShader` objects for the active backend.

Why shadercross at runtime:

- reflection removes hand-maintained sampler/storage counts;
- the same source supports Vulkan today and DXIL/MSL later;
- shadercross does not accept GLSL, so glslang is still required for the GLSL
  front end.

DXC, which shadercross needs for DXIL, is a large LLVM-based dependency. The
first build enables SPIR-V/Vulkan and leaves DXC off. A later build option can
turn on DXIL and MSL without changing shader sources.

### D9. Testing and fallback

`psx_test_gpu` gains `--renderer software|gpu|auto` (default software). The GPU
mode creates an offscreen device, runs the same manifest, downloads raw VRAM,
and applies the existing exact/coverage rules. Transfer-only tests remain
exact. Raster tests keep coverage mode. The JaCzekanski GPU references are the
best place to extend the manifest once their BIOS/DMA path is wired.

The GPU backend is attempted only in the windowed app. `auto` selects it when
the device is usable; an explicit `gpu` that fails reports the reason and falls
back. The software renderer stays the default for the CLI, tests, tracing, and
any machine without a GPU.

### D10. Settings and defaults

New `[video]` keys:

- `renderer = auto|software|gpu`, default `auto` in the app, `software` in the
  CLI;
- `scale_filter = nearest|bilinear|bicubic|xbr`, default `nearest`;
- `xbr_scale = 2|4`, default `4`;
- `antialias = off|2|4|8`, default `off`.

Command-line options mirror the persisted settings. Renderer changes apply at
the next boot. Filter and AA changes apply live. Invalid values keep their
default and add a settings warning, matching the existing parser.

### D11. Memory and lifetime

No new heap allocation in `psx_core`. `Gpu` keeps the renderer pointers and
plain counters. The `psx_gpu` backend owns its SDL resources (device, pipelines,
textures, samplers, transfer buffers) and releases them explicitly. CPU staging
for uploads/readback is allocated from the machine or frontend arena.

The backend must outlive the running worker, and the worker must be stopped
before the device is destroyed. The frontend creates the device before starting
a session, attaches the backend to `Gpu`, and detaches it after the worker
stops.

## Risks / Trade-offs

- **Blend and mask approximations** -> visual differences in semi-transparent
  effects and textured mask bits. Mitigation: keep the software renderer as a
  per-session fallback, compare against coverage references, and test real
  games; document the known gaps.
- **Phase churn** -> games that render and sample textures repeatedly can split
  phases often. Mitigation: dirty-tile footprint tracking, counters for phase
  count, and a conservative initial implementation that can be tuned.
- **MSAA resolve and mask bits** -> resolving alpha/stencil at edges can change
  the mask value sampled by later primitives. Mitigation: AA defaults off,
  mask-check draws force a rebuild from raw, and the golden suite runs with AA
  off.
- **Colour target as a storage texture** -> the raw-to-colour convert pass needs
  storage-write access to the render target format. Mitigation: fall back to a
  second CPU upload if the backend rejects the usage combination.
- **Shader toolchain weight** -> glslang and SDL_shadercross add configure and
  build time; DXC is much larger. Mitigation: build shader tooling only when
  the GPU renderer is enabled, keep DXC off by default, and cache CPM sources.
- **Threading and fences** -> publishing a texture before its command buffer
  completes produces tearing or validation errors. Mitigation: one fence per
  published frame, a ring of textures, and no cross-thread command-buffer use.
- **Guest readback stalls** -> a GP0(C0) forces a full GPU drain. Mitigation:
  rare-path only; keep the software path for games that read VRAM heavily.
- **xBR cost and quality** -> xBR 4x at 640x480 can be expensive on integrated
  GPUs. Mitigation: offer 2x, default 4x only when the frame budget allows, and
  measure with the GPU counters.
- **SDL_GPU backend availability** -> SPIR-V/Vulkan only in the first build.
  Mitigation: `auto` falls back to software; shadercross leaves the DXIL/MSL
  path open.

## Migration Plan

1. Land the core renderer interface and the software implementation wrapper
   with no behavior change.
2. Land the untextured GPU vertical slice behind `--renderer gpu` and validate
   it offscreen.
3. Add textures, blending, mask, transfers, and phases.
4. Switch the windowed app to GPU presentation and ImGui SDLGPU3.
5. Enable `auto` for the windowed app after the GPU golden mode passes and a
   real-game smoke test is available.
6. Keep `software` one setting away for any regression; no persisted data
   migration is required beyond the new optional keys.

## Open Questions

None that change the approach. xBR's default factor (4x) and the phase
footprint granularity can be tuned during implementation without changing the
specs or task breakdown.
