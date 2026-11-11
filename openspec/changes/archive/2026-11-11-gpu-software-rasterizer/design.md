# Design

## Context

`src/v2/gpu.cpp` is a stub: it decodes fill (`0x02`) and CPU-to-VRAM upload (`0xA0`),
stores a few draw-state words, and exposes a static GPUSTAT. `gpu.gp0_params[3]`
cannot hold a quad packet. The machine owns a single 1024x512 15-bit VRAM buffer in
its persistent arena and the SDL frontend reads it directly.

v2 has no GPU clock, no GP0 FIFO, no DMA, no timers, and no interrupt controller.
GPUSTAT ready bits are therefore always asserted, and the rasterizer runs
synchronously in the `gpu_write` path. See `proposal.md` for motivation and
`specs/emulator/gpu/spec.md` for the behavior contract.

Validation assets:

- `roms/tests/PeterLemon-PSX/GPU/16BPP/` contains prebuilt, bare-metal PS-EXEs that
  write GP0 directly, need no BIOS or DMA, loop after drawing, and ship a reference
  PNG per test. They are runnable in the current v2 environment.
- `roms/tests/JaCzekanski-ps1-tests/gpu/` has 1024x512 VRAM references but its tests
  use libpsn00b DMA, timers, and vblank interrupts. They are not runnable yet and are
  deliberately outside this change.

## Goals / Non-Goals

**Goals:**

- Decode GP0 polygons and rectangles into a compact primitive and render them into
  VRAM with the documented fill, clipping, texturing, dithering, blending, and mask
  behavior.
- Keep `gpu.cpp` about the device protocol and `raster.cpp` about pixels, joined by
  one narrow primitive seam.
- Make the hot loops allocation-free, span-based, and shaped so the compiler can
  auto-vectorize the arithmetic stages.
- Establish a golden-image harness that runs today.

**Non-Goals:**

- Lines, display scanout, timing, DMA, texture-cache emulation, 24bpp output, 2MB
  VRAM.
- A queued draw list, worker threads, or hand-written SIMD. The seam is chosen so a
  queue can be added later without changing raster math.

## Decisions

### D1. Render immediately, behind a primitive seam

```
       GP0 words                    RasterPrim
+--------------------+          +------------------------+
| gpu.cpp            |  ----->  | raster.cpp             |
|  command lengths   |          |  reject / clip         |
|  draw state        |          |  edges -> spans        |
|  transfers / fill  |          |  pixel pipeline        |
+---------+----------+          +-----------+------------+
          |                                 |
          v                                 v
      GPUSTAT                          VRAM u16[1024*512]
```

`gpu.cpp` calls `raster_draw(vram, &state, &prim)` when the last parameter word of a
primitive arrives. This preserves submission order exactly, needs no hazard
tracking, and matches the only timing model v2 has: draw when written.

Alternatives rejected for now:

- **Monolithic gpu.cpp**: fewer files, but pixel loops and protocol state tangle and
  the seam has to be carved out later anyway.
- **Per-frame draw list**: bulk rendering and replay, but every VRAM read, copy, and
  scanout becomes a flush point, and draw ordering bugs become subtle. Worth
  revisiting only when a GPU clock and DMA exist.
- **Tile/bin deferred rendering**: the eventual performance architecture, but it
  requires the draw list first and adds hazard barriers. Not a first slice.

### D2. Data layout and ownership

All new state is plain data. `RasterState` is a snapshot of the draw registers and
`RasterPrim` is a stack local built by the decoder. Neither allocates.

```c++
enum class PrimKind : u8 { Triangle, Quad, Rect };

enum : u16 {
    PRIM_TEXTURED = 1 << 0,
    PRIM_RAW      = 1 << 1,
    PRIM_SEMI     = 1 << 2,
    PRIM_GOURAUD  = 1 << 3,
    PRIM_FLIP_X   = 1 << 4,
    PRIM_FLIP_Y   = 1 << 5,
};

struct RasterVertex {
    s32 x, y;     // after 11-bit sign extension, before drawing offset
    u8 r, g, b;
    u8 u, v;
};

struct RasterPrim {
    PrimKind kind;
    u16 flags;
    u8 count;
    u16 clut;
    u16 tpage;    // packet attribute for textured polygons, else 0
    RasterVertex verts[4];
};

struct RasterState {
    u32 tpage;        // GP0(E1h)
    u32 tex_window;   // GP0(E2h)
    s32 offset_x, offset_y;
    s32 area_left, area_top, area_right, area_bottom;
    u8 mask_set, mask_check;
};
```

`raster.h` includes only `base.h`; it does not know about `Gpu`. `gpu.h` includes
`raster.h`. VRAM stays machine-owned; the rasterizer receives the pointer and writes
in place. There is no per-primitive heap or arena traffic, and no frame-scratch
buffer to reset.

The `RasterPrim` limit of four vertices is structural: the GPU has no larger
rendering primitive once a quad is split.

### D3. A 256-entry command-length table

Because the opcode byte includes every rendering flag, one table indexed by the full
8-bit opcode covers all polygon and rectangle variants:

```
params(opcode) = vertices * (1 + textured + gouraud) - gouraud
                 + extra
```

where `vertices` is 3 or 4 for polygons, `extra` accounts for the optional rectangle
size word, and the `-gouraud` term removes vertex 0's color word, which is carried in
the command word.

Polygon maximum is 11 parameter words (textured Gouraud quad); with the command word
that is 12, so the GPU command buffer grows from 3 to 11 entries.

Fixed-length commands use the table; the streaming commands stay explicit:

- `0x00` NOP, `0x01` cache clear, `0x1F` IRQ: no parameters.
- `0x02` fill: 2 parameters.
- `0xE1`-`0xE6`: parameter carried in the command word.
- `0x80` copy: 3 parameters.
- `0xA0` upload: 2 parameters, then halfword data until the pixel count is consumed.
- `0xC0` readback: deferred with the readback timing model.
- Lines (`0x40`-`0x5F`) keep their documented lengths so the decoder stays in sync,
  but produce no primitive; polyline mode consumes words to the documented
  terminator. Rendering lines is out of scope.

The table is a compile-time constant generated by a `constexpr` function from the
command families, not a hand-maintained literal, so the counts are auditable against
`ps1_docs/gpu/render-polygon-commands.md`.

### D4. Decode into one primitive, then hand it over

The decoder fills vertices in packet order:

```
polygon:  color (command word) | for each vertex: [color] vertex [uv]
quad:     vertices 1-2-3-4, one primitive
rect:     color (command word) | vertex [uv] [size]
```

- Vertex fields are 11-bit signed and are sign-extended by the documented wrap rule.
- The first UV word's upper half is the CLUT; the second UV word's upper half is the
  texture-page attribute. Later UV words must not change it.
- The drawing offset is applied inside the rasterizer, not during decode, so
  `RasterPrim` stays a pure wire-format record.
- `GP0(E1h)` supplies draw mode for rectangles and for bits 9+ of polygons. For
  textured polygons, bits 0-8 (texture base, semi mode, depth) come from the packet
  attribute; bits 9-10 and 12-13 (dither, draw-to-display, flips) stay from `E1`.
  Bit 11 is the 2MB-only page-Y bit and is not used by this change. This is resolved
  once per primitive, not per pixel.
- `GP1(00h)` clears the draw state and the pending command buffer.

### D5. Span rasterization with a top-left fill rule

Triangles are convex, so each scanline has exactly one span. That removes per-pixel
edge tests and makes the inner loop a linear ramp with a contiguous store.

```
polygon
  -> reject edge-length violations, degenerate area
  -> normalise winding (swap two vertices when signed area is negative)
  -> build three edge functions, biased for the top-left rule
  -> for y in visible rows:
         solve x_left and x_right from the two active edges
         clamp to drawing area and VRAM
         emit one span
```

The hardware edge walk is reproduced in exact integer arithmetic. For each
scanline, the left bound is the floor of the edge position. The right bound is
exclusive, and drops one more when a slanted edge lands exactly on an integer;
vertical edges stay exact. This matches the documented lower-right exclusion and
the observed hardware maps (a right triangle spans ten pixels in row 0 and one in
its last row). Coordinates are at most 11 bits before the offset, so the products
stay well inside 32 bits.

Because the spans are half-open and both triangles of a quad meet on the same
boundary, the shared diagonal is covered exactly once. The quad is drawn as
triangles `1-2-3` then `2-3-4`, in that order, because the order is observable for
semi-transparent quads.

Rectangles bypass edge setup and emit axis-aligned spans directly. Fill masks and
aligns its position/size per `ps1_docs/gpu/memory-transfer-commands.md`.

### D6. Pixel pipeline: two writers, branchless stages

The primitive's mode is resolved once. The two inner writers are:

- **Untextured**: constant (flat) or ramped (Gouraud) 8-bit colour, optional dither,
  quantize to 5 bits, optional blend, mask, store.
- **Textured**: sample texel, optional modulate, optional dither, quantize, optional
  blend, mask, store.

Order is fixed: modulate in 8-bit, add dither, saturate, shift to 5-bit, then blend
against the 5-bit destination. This matches the pipeline described in
`ps1_docs/gpu/misc.md`.

Specific choices:

- **Modulation** is `(texel << 3) * color >> 7`, saturated to 255. `0x808080` is the
  identity.
- **Dithering** uses the documented 4x4 offset table, applied only to Gouraud or
  modulated polygons. Rectangle commands never dither, and flat untextured polygons
  do not dither.
- **Semi-transparency** works on unpacked 5-bit channels with floor arithmetic:
  `(B+F)/2`, `min(B+F,31)`, `max(B-F,0)`, `min(B+F/4,31)`. For these four modes this
  is equivalent to the 8-bit expansion/blend/truncate formulation for every input
  pair, and it stays in a lane width the compiler can vectorize. Any rounding
  disagreement is resolved by the reference images.
- **Mask bit**: check-mask skips a write when the destination bit 15 is set; set-mask
  forces bit 15 on output. Fill ignores both.
- **Transparent texels** (fetched colour `0x0000`) suppress the write. This is a write
  mask, not an early loop exit, so a span remains a straight-line loop.
- **Bit 15 of output** follows set-mask; when set-mask is off it is the texel's bit 15
  for textured primitives and zero for untextured ones.

The span is clipped before the writer, so no stage performs bounds checks.

### D7. Texture sampling

Depth is resolved outside the span loop. Addresses are computed per axis:

```
u = texture_window(u)
v = texture_window(v)
addr = ((page_x + u) & 1023) + (((page_y + v) & 511) << 10)

4bpp:  word = vram[addr >> 2]; index = (word >> ((u & 3) * 4)) & 0xF
       colour = vram[clut_x + index, clut_y]
8bpp:  word = vram[addr >> 1]; index = (word >> ((u & 1) * 8)) & 0xFF
       colour = vram[clut_x + index, clut_y]
15bpp: colour = vram[addr]
```

- Coordinates wrap per axis, matching the documented per-axis VRAM wrapping and the
  `texture-overflow` case in the JaCzekanski suite.
- 4bpp CLUTs are 16 halfwords and 8bpp CLUTs are 256; both are copied into a local
  array once per textured primitive so index lookups stay in L1. This is safe because
  nothing else writes VRAM during a primitive, and it keeps sampling independent of
  the CLUT's VRAM address.
- Rectangles use the `E1` texture page and their UV advances by exactly `(+1, 0)` or
  `(-1, 0)` with the flip bits. That makes the sprite path contiguous and the best
  auto-vectorization candidate.
- Polygon UVs are affine and may step by arbitrary amounts, so generic textured spans
  remain scalar. A span is split at 256-coordinate boundaries to keep the UV step
  regular and avoid mid-span window wraps.

### D8. Aliasing and self-referential textures

A texture page or CLUT may overlap the primitive's destination rectangle. Before
choosing a kernel, the rasterizer compares the texture page/CLUT box with the
destination bounding box:

- disjoint: the vector-friendly kernel may treat reads and writes as non-aliasing;
- overlapping: use the scalar, per-pixel ordered path.

This keeps the common case vectorizable without making a self-referential draw
undefined. The exact hardware ordering for that case is not documented, so matching
it remains a known limitation rather than a guessed behavior.

### D9. Vectorization rules

- Write spans as `for (s32 i = 0; i < count; i++)` with indexed affine values
  (`base + delta * i`), not pointer-chasing recurrences.
- Use `s32`/`u32` counters. `iz` is 64-bit and must not appear as a pixel-loop
  induction variable.
- Keep stage arithmetic in one lane width per loop; avoid mixed `u8`/`u16`/`u32`
  conversions inside the loop.
- Express saturation and masking as comparisons/selects and min/max, never as
  control flow.
- Specialise by primitive and by texture depth, not per pixel.
- Do not add intrinsics or `-march` flags in this change. Measure first; the
  `psx2_test_gpu` run doubles as a correctness gate, and a timing comparison can
  come later.

### D10. VRAM transfers

Transfers are absolute VRAM operations: no drawing offset and no drawing-area clip.

- **Fill (`0x02`)**: `X & 0x3F0`, `Y & 0x1FF`,
  `((Xsize & 0x3FF) + 0x0F) & ~0x0F`, `Ysize & 0x1FF`; zero size draws nothing;
  writes wrap per axis; mask settings do not apply.
- **Copy (`0x80`)**: sizes decode as `((raw - 1) & mask) + 1`, so raw zero means
  maximum; source and destination wrap per axis; mask settings apply. Row-by-row
  forward copy is the chosen behavior for overlapping regions.
- **Upload (`0xA0`)**: destination and size as above; incoming words supply two
  halfwords each; an odd pixel count consumes one extra halfword as documented.

Size fields and wrap behavior come from `ps1_docs/gpu/memory-transfer-commands.md`.
VRAM-to-CPU readback (`0xC0`) is deferred with the readback timing model.

### D11. Golden-image harness

`psx2_test_gpu` follows the `psx2_test_peterlemon` shape: no BIOS, load a PS-EXE,
step a fixed instruction budget, then inspect VRAM.

```
manifest: name | exe path | reference png path [| exact|coverage]
run:      psx_exe_load -> N steps -> derive displayed image -> compare -> report
```

- The reference set is the PeterLemon 16BPP GPU suite. `RenderLine` (lines are out of
  scope) and the 24BPP transfer test are excluded from the default manifest.
- The tests set a 320x240 NTSC display and draw in the top 209 rows; their reference
  PNGs are 320x224. The harness derives the image from VRAM starting at the display
  origin (0,0) for `reference_width x reference_height`. The first run confirms the
  crop; if the references are offset, the harness gains an explicit origin.
- The PeterLemon PNGs are gamma-transformed display captures, not raw framebuffer
  dumps. A documented half blend (`15/31`) appears as `21/31`, and Gouraud results
  fit a consistent gamma of about 0.53. Exact color comparison against them is
  therefore invalid. The manifest marks those tests `coverage`, which compares the
  set of drawn pixels instead of their colors and still validates geometry,
  clipping, texture coverage, and mask behavior. `MemoryTransfer16BPP` stays `exact`.
- Exact mode reduces each reference channel with `>>3` before comparison. This works
  for both the PeterLemon `(v << 3) | 7` expansion and the raw JaCzekanski `v << 3`
  references.
- `stb_image.h` is added next to the existing `stb_image_write.h` to read references;
  failures can be written back as PNG for inspection.
- Each test loops forever after drawing, so the image stabilizes regardless of the
  budget. The budget default follows the CPU runner; `--budget` overrides it.

## Risks / Trade-offs

- **Hardware edge rule** -> Exact integer edge positions with half-open spans; the
  flat and coverage references arbitrate. A one-pixel edge difference is the first
  expected failure class.
- **PeterLemon references are gamma display captures** -> Those entries use coverage
  comparison. Exact color, Gouraud magnitude, dither, and blending validation is
  deferred to the raw-VRAM JaCzekanski suite.
- **Quad diagonal double blending** -> Half-open spans and fixed triangle submission
  order; coverage cannot see double blending, so the raw-VRAM suite owns it.
- **Semi-transparency rounding** -> Floor arithmetic on 5-bit channels matches the
  documented formulas and the JaCzekanski raw `transparency/vram.png`; PeterLemon
  coverage cannot validate the color result.
- **Dither truncation point** -> Dither is added in 8-bit before the shift to 5-bit;
  exact validation waits for the raw-VRAM suite.
- **UV precision and wrap** -> 8-bit texture coordinates with per-axis VRAM wrap; the
  texture and texture-window references cover the normal cases. The JaCzekanski
  `uv-interpolation` and `texture-overflow` cases remain deferred.
- **Raw texture plus Gouraud dithering** -> The docs define dither by "uses Gouraud
  shading or modulation"; raw textures ignore vertex colour. The implementation
  treats raw as not dithered. This is a documented assumption until a reference
  covers it.
- **Self-referential textures** -> Scalar ordered path when source and destination
  boxes overlap; hardware ordering is undocumented.
- **Overlapping VRAM copies** -> Forward row copy; the dedicated JaCzekanski overlap
  test is deferred.
- **MSVC auto-vectorization** is weaker than clang's at `/O2` and the x64 baseline is
  SSE2. The loop shapes are the portable part; explicit flags or intrinsics are a
  later, measured change.
- **No timing or DMA** -> The JaCzekanski GPU suite and GPUSTAT-dependent tests stay
  out of the default manifest. Adding them requires timers, IRQs, and DMA, which is a
  separate change.
- **Display crop assumption** -> The harness assumes a top-left 320x224 cut of the
  display. The first comparison confirms or corrects it.

## Open Questions

- When display scanout lands, should it reuse the raster module's span/format
  helpers, or stay a separate presenter path?
- Once a GPU clock exists, is an immediate draw list still worth adding, given that
  VRAM reads and copies force drains?
