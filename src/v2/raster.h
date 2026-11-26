#pragma once

#include "base.h"

// Immutable snapshot of the draw registers that apply to one primitive.
// Field meanings mirror GP0(E1h)..GP0(E6h); see
// ps1_docs/gpu/rendering-attributes.md.
struct RasterState {
    u32 tpage;
    u32 tex_window;
    s32 offset_x;
    s32 offset_y;
    s32 area_left;
    s32 area_top;
    s32 area_right;
    s32 area_bottom;
    u8 mask_set;
    u8 mask_check;
    // GP0(E1) DFE and GP1(08) interlace + GPUSTAT.31; with DFE=0 in 480i the
    // row whose parity matches the field bit is not drawn.
    u8 dfe;
    u8 interlace;
    u8 field_bit;
    // Optional per-pixel writer tags for the GPU command trace: one u16 per
    // written pixel holding `tag`, the ordinal of the command that drew it. Null
    // unless tracing is enabled, so the rasterizer pays one branch per pixel.
    u16* tags;
    u16 tag;
    // Presentation choice: sample four texels per pixel instead of one.
    bool bilinear;
};

enum class PrimKind : u8 {
    Triangle,
    Quad,
    Rect,
};

// Opcode flag bits, named after the fields in
// ps1_docs/gpu/render-polygon-commands.md and render-rectangle-commands.md.
enum : u16 {
    PRIM_TEXTURED = 1 << 0, // TME
    PRIM_RAW = 1 << 1,      // TGE
    PRIM_SEMI = 1 << 2,     // ABE
    PRIM_GOURAUD = 1 << 3,  // IIP
    PRIM_FLIP_X = 1 << 4,   // Rectangle texture X flip
    PRIM_FLIP_Y = 1 << 5,   // Rectangle texture Y flip
};

// A vertex as it arrives on the wire, after the 11-bit fields are sign
// extended. The drawing offset, clipping, and interpolation happen in the
// rasterizer.
struct RasterVertex {
    s32 x;
    s32 y;
    u8 r;
    u8 g;
    u8 b;
    u8 u;
    u8 v;
};

// The largest rendering primitive is a quad, which becomes two triangles.
// `clut` and `tpage` are the packed packet attributes; `tpage` is ignored for
// rectangles, which take their page from RasterState.
struct RasterPrim {
    PrimKind kind;
    u16 flags;
    u8 count;
    u16 clut;
    u16 tpage;
    u16 size_x; // rectangles only
    u16 size_y; // rectangles only
    RasterVertex verts[4];
};

// Renders one primitive into the 1024x512 15-bit frame buffer. The rasterizer
// allocates nothing and writes directly into VRAM.
void raster_draw(u16* vram, RasterState const* state, RasterPrim const* prim);

// Renders one line segment with the drawing offset and inclusive drawing-area
// clip applied. Colors are 0x00BBGGRR. ps1_docs/gpu/render-line-commands.md
void raster_draw_line(u16* vram, RasterState const* state, s32 x0, s32 y0, s32 x1, s32 y1,
                      u32 color0, u32 color1, bool gouraud, bool semi);
