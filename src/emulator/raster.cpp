#include "raster.h"

#include "color.h"

#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#endif

// The rasterizer targets the hardware frame buffer directly.
// ps1_docs/gpu/video-memory-vram.md
inline constexpr s32 RASTER_WIDTH = 1024;
inline constexpr s32 RASTER_HEIGHT = 512;

// ps1_docs/gpu/misc.md: 24-bit to 15-bit dither offsets, indexed by (y & 3, x & 3).
static const s8 DITHER[16] = {
    -4, 0, -3, 1, 2, -2, 3, -1, -3, 1, -4, 0, 3, -1, 2, -2,
};

// GP0(E1) DFE: with the field drawn at half rate (DFE=0 in 480i), a row whose
// parity matches GPUSTAT.31 is skipped. ps1_docs/gpu/misc.md
static bool row_enabled(RasterState const* state, s32 y) {
    return state->dfe != 0 || state->interlace == 0 || ((y & 1) != state->field_bit);
}

struct RasterVertexEx {
    s32 x;
    s32 y;
    s32 u;
    s32 v;
    u8 r;
    u8 g;
    u8 b;
};

struct Triangle {
    RasterVertexEx verts[3];
    s32 denom;
    s32 gr_dx;
    s32 gg_dx;
    s32 gb_dx;
    s32 gr_dy;
    s32 gg_dy;
    s32 gb_dy;
    // Texture gradients are 16.16 texels per pixel. The wider fraction keeps the
    // truncation error from reaching a texel boundary across a span; s64 because
    // a near-degenerate sliver can produce a gradient beyond 32-bit 16.16.
    s64 gu_dx;
    s64 gv_dx;
    s64 gu_dy;
    s64 gv_dy;
    // Exact 16.16 texture coordinate at the triangle's top-left corner. The
    // truncated gradients accumulate their error from that corner, matching the
    // hardware span walker, which grows the error from the top scanline and the
    // left edge instead of from the primitive's first vertex.
    s64 gu_origin;
    s64 gv_origin;
    s32 x_min;
    s32 y_min;
};

struct TextureInfo {
    u16 const* vram;
    s32 page_x;
    s32 page_y;
    s32 clut_x;
    s32 clut_y;
    s32 mask_x;
    s32 mask_y;
    s32 offset_x;
    s32 offset_y;
    // Derived from the mask and offset pair in make_texture.
    u32 mask_u{};
    u32 mask_v{};
    u32 or_u{};
    u32 or_v{};
    u32 depth;
};

// One scanline worth of rasterizer state. Textured spans use the texture fields;
// untextured spans ignore them.
struct SpanParams {
    // Per-scanline fields are rewritten on every row of a span.
    u16* dst{};
    s32 count{};
    s32 x{};
    s32 y{};
    bool flat{};
    bool dither{};
    bool semi{};
    bool mask_set;
    bool mask_check;
    u32 semi_mode;
    s32 r{};
    s32 g{};
    s32 b{};
    s32 dr{};
    s32 dg{};
    s32 db{};
    TextureInfo tex{};
    bool raw;
    s64 u{};
    s64 v{};
    s64 du{};
    s64 dv{};
    u16* tag_dst{};
    u16 tag;
};

static inline s32 clamp_s32(s32 value, s32 lo, s32 hi) {
    return value < lo ? lo : (value > hi ? hi : value);
}

static inline u32 clamp_u8(s32 value) { return (u32)clamp_s32(value, 0, 255); }

static inline s32 min_s32(s32 a, s32 b) { return a < b ? a : b; }

static inline s32 max_s32(s32 a, s32 b) { return a > b ? a : b; }

static u32 effective_tpage(RasterState const* state, RasterPrim const* prim) {
    if ((prim->flags & PRIM_TEXTURED) && prim->kind != PrimKind::Rect) {
        // Textured polygons take the page base, semi mode, and depth from the
        // packet attribute; dither and flips stay in the draw-mode register.
        // ps1_docs/gpu/rendering-attributes.md
        return (state->tpage.value & ~0x1FFu) | ((u32)prim->tpage & 0x1FFu);
    }
    return state->tpage.value;
}

union ClutBits {
    u16 value;
    BitField<0, 6, u16> clut_x;
    BitField<6, 9, u16> clut_y;
};

static TextureInfo make_texture(u16 const* vram, u32 tpage, u16 clut, u32 tex_window) {
    TpageBits tpage_bits;
    tpage_bits.value = tpage;
    TexWindowBits window_bits;
    window_bits.value = tex_window;
    ClutBits clut_bits;
    clut_bits.value = clut;
    TextureInfo tex{
        .vram = vram,
        .page_x = (s32)((u32)tpage_bits.page_x * 64),
        .page_y = (s32)((u32)tpage_bits.page_y * 256),
        .clut_x = (s32)((u32)clut_bits.clut_x * 16),
        .clut_y = (s32)((u32)clut_bits.clut_y),
        .mask_x = (s32)((u32)window_bits.mask_x),
        .mask_y = (s32)((u32)window_bits.mask_y),
        .offset_x = (s32)((u32)window_bits.offset_x),
        .offset_y = (s32)((u32)window_bits.offset_y),
        .depth = (u32)tpage_bits.color_depth,
    };
    // The window runs in 8-pixel units. Fold the mask/offset pair once per
    // primitive instead of recomputing it for every texel.
    tex.mask_u = ~((u32)tex.mask_x * 8u);
    tex.mask_v = ~((u32)tex.mask_y * 8u);
    tex.or_u = (u32)(tex.offset_x & tex.mask_x) * 8u;
    tex.or_v = (u32)(tex.offset_y & tex.mask_y) * 8u;
    return tex;
}

// ps1_docs/gpu/rendering-attributes.md: texture window mask/offset in 8-pixel
// units, followed by per-axis VRAM wrapping.
template <bool Window>
static inline u16 sample_texel_4bpp_cached(TextureInfo const& tex, u16 const* clut, s32 u, s32 v) {
    u &= 0xFF;
    v &= 0xFF;
    if constexpr (Window) {
        u = (s32)(((u32)u & tex.mask_u) | tex.or_u);
        v = (s32)(((u32)v & tex.mask_v) | tex.or_v);
    }

    s32 tx = (tex.page_x + (u >> 2)) & (RASTER_WIDTH - 1);
    s32 ty = (tex.page_y + v) & (RASTER_HEIGHT - 1);
    u16 word = tex.vram[(iz)ty * RASTER_WIDTH + tx];
    u32 index = (word >> ((u & 3) * 4)) & 0xF;
    return clut[index];
}

template <u32 Depth, bool Window>
static inline u16 sample_texel_depth(TextureInfo const& tex, s32 u, s32 v) {
    u &= 0xFF;
    v &= 0xFF;
    if constexpr (Window) {
        u = (s32)(((u32)u & tex.mask_u) | tex.or_u);
        v = (s32)(((u32)v & tex.mask_v) | tex.or_v);
    }

    if constexpr (Depth == 0) {
        s32 tx = (tex.page_x + (u >> 2)) & (RASTER_WIDTH - 1);
        s32 ty = (tex.page_y + v) & (RASTER_HEIGHT - 1);
        u16 word = tex.vram[(iz)ty * RASTER_WIDTH + tx];
        u32 index = (word >> ((u & 3) * 4)) & 0xF;
        s32 cx = (tex.clut_x + (s32)index) & (RASTER_WIDTH - 1);
        s32 cy = tex.clut_y & (RASTER_HEIGHT - 1);
        return tex.vram[(iz)cy * RASTER_WIDTH + cx];
    } else if constexpr (Depth == 1) {
        s32 tx = (tex.page_x + (u >> 1)) & (RASTER_WIDTH - 1);
        s32 ty = (tex.page_y + v) & (RASTER_HEIGHT - 1);
        u16 word = tex.vram[(iz)ty * RASTER_WIDTH + tx];
        u32 index = (word >> ((u & 1) * 8)) & 0xFF;
        s32 cx = (tex.clut_x + (s32)index) & (RASTER_WIDTH - 1);
        s32 cy = tex.clut_y & (RASTER_HEIGHT - 1);
        return tex.vram[(iz)cy * RASTER_WIDTH + cx];
    } else {
        s32 tx = (tex.page_x + u) & (RASTER_WIDTH - 1);
        s32 ty = (tex.page_y + v) & (RASTER_HEIGHT - 1);
        return tex.vram[(iz)ty * RASTER_WIDTH + tx];
    }
}

static bool edge_within_limits(RasterVertexEx const& a, RasterVertexEx const& b) {
    s32 dx = b.x - a.x;
    s32 dy = b.y - a.y;
    if (dx < 0) {
        dx = -dx;
    }
    if (dy < 0) {
        dy = -dy;
    }
    return dx <= 1023 && dy <= 511;
}

static bool triangle_edges_ok(RasterVertexEx const* v) {
    return edge_within_limits(v[0], v[1]) && edge_within_limits(v[1], v[2]) &&
           edge_within_limits(v[2], v[0]);
}

static bool quad_edges_ok(RasterVertexEx const* v) {
    // Perimeter edges plus the 2-3 diagonal; 1-4 is not compared.
    // ps1_docs/gpu/rendering-attributes.md
    return edge_within_limits(v[0], v[1]) && edge_within_limits(v[1], v[3]) &&
           edge_within_limits(v[3], v[2]) && edge_within_limits(v[2], v[0]) &&
           edge_within_limits(v[1], v[2]);
}

// Polygon coverage tests each pixel against the three directed edges with the
// hardware top-left rule. A pixel exactly on an edge belongs to the polygon only
// when that edge is a top or left edge, so two polygons that share an edge cover
// each pixel exactly once. Testing the pixel position also absorbs the one-pixel
// gaps a mesh leaves between primitives whose shared vertices do not coincide,
// which otherwise show the cleared frame buffer.
// ps1_docs/gpu/render-polygon-commands.md
static inline s32 edge_function(RasterVertexEx const& a, RasterVertexEx const& b, s32 x, s32 y) {
    return (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
}

static inline bool edge_is_top_left(RasterVertexEx const& a, RasterVertexEx const& b) {
    return b.y < a.y || (b.y == a.y && b.x > a.x);
}

static inline bool pixel_covered(RasterVertexEx const* v, s32 x, s32 y) {
    s32 e0 = edge_function(v[0], v[1], x, y);
    if (e0 < 0 || (e0 == 0 && !edge_is_top_left(v[0], v[1]))) {
        return false;
    }
    s32 e1 = edge_function(v[1], v[2], x, y);
    if (e1 < 0 || (e1 == 0 && !edge_is_top_left(v[1], v[2]))) {
        return false;
    }
    s32 e2 = edge_function(v[2], v[0], x, y);
    return e2 >= 0 && (e2 != 0 || edge_is_top_left(v[2], v[0]));
}

static s32 gradient_x(s32 a0, s32 a1, s32 a2, RasterVertexEx const* v, s32 denom) {
    s64 num = (s64)(a0 - a2) * (v[1].y - v[2].y) - (s64)(a1 - a2) * (v[0].y - v[2].y);
    return (s32)((num * 256) / denom);
}

static s32 gradient_y(s32 a0, s32 a1, s32 a2, RasterVertexEx const* v, s32 denom) {
    s64 num = (s64)(a1 - a2) * (v[0].x - v[2].x) - (s64)(a0 - a2) * (v[1].x - v[2].x);
    return (s32)((num * 256) / denom);
}

// 16.16 texture-coordinate gradient per pixel. Narrowing to 16.16 before the
// division keeps the per-pixel truncation below 1/65536 texel, so the sampled
// texel cannot drift across a long span.
// ps1_docs/gpu/render-polygon-commands.md
static s64 plane_numerator_x(s32 a0, s32 a1, s32 a2, RasterVertexEx const* v) {
    return (s64)(a0 - a2) * (v[1].y - v[2].y) - (s64)(a1 - a2) * (v[0].y - v[2].y);
}

static s64 plane_numerator_y(s32 a0, s32 a1, s32 a2, RasterVertexEx const* v) {
    return (s64)(a1 - a2) * (v[0].x - v[2].x) - (s64)(a0 - a2) * (v[1].x - v[2].x);
}

static s64 texture_gradient(s64 num, s32 denom) { return (num * 65536) / denom; }

// Exact 16.16 value of the plane at (x, y), without the gradient truncation.
static s64 plane_value_exact(s32 base, s64 num_x, s64 num_y, s32 denom, s32 x, s32 y, s32 ax,
                             s32 ay) {
    s64 whole = (s64)base * denom + num_x * (s64)(x - ax) + num_y * (s64)(y - ay);
    return (whole * 65536) / denom;
}

template <bool Textured, bool Gouraud>
static bool setup_triangle(RasterState const* state, RasterPrim const* prim, iz i0, iz i1, iz i2,
                           Triangle* tri) {
    RasterVertex const* src[3] = {&prim->verts[i0], &prim->verts[i1], &prim->verts[i2]};
    for (iz i = 0; i < 3; i++) {
        tri->verts[i].x = src[i]->x + state->offset_x;
        tri->verts[i].y = src[i]->y + state->offset_y;
        tri->verts[i].u = src[i]->u;
        tri->verts[i].v = src[i]->v;
        tri->verts[i].r = src[i]->r;
        tri->verts[i].g = src[i]->g;
        tri->verts[i].b = src[i]->b;
    }

    RasterVertexEx const* v = tri->verts;
    tri->denom = (v[0].x - v[2].x) * (v[1].y - v[2].y) - (v[1].x - v[2].x) * (v[0].y - v[2].y);
    if (tri->denom == 0) {
        return false;
    }

    // Color gradients are only consumed by Gouraud triangles and texture
    // gradients only by textured ones; the policy is fixed per primitive, so
    // skip the divisions the primitive will never read.
    if constexpr (Gouraud) {
        tri->gr_dx = gradient_x(v[0].r, v[1].r, v[2].r, v, tri->denom);
        tri->gg_dx = gradient_x(v[0].g, v[1].g, v[2].g, v, tri->denom);
        tri->gb_dx = gradient_x(v[0].b, v[1].b, v[2].b, v, tri->denom);
        tri->gr_dy = gradient_y(v[0].r, v[1].r, v[2].r, v, tri->denom);
        tri->gg_dy = gradient_y(v[0].g, v[1].g, v[2].g, v, tri->denom);
        tri->gb_dy = gradient_y(v[0].b, v[1].b, v[2].b, v, tri->denom);
    }

    tri->x_min = min_s32(v[0].x, min_s32(v[1].x, v[2].x));
    tri->y_min = min_s32(v[0].y, min_s32(v[1].y, v[2].y));
    if constexpr (Textured) {
        s64 u_nx = plane_numerator_x(v[0].u, v[1].u, v[2].u, v);
        s64 u_ny = plane_numerator_y(v[0].u, v[1].u, v[2].u, v);
        s64 v_nx = plane_numerator_x(v[0].v, v[1].v, v[2].v, v);
        s64 v_ny = plane_numerator_y(v[0].v, v[1].v, v[2].v, v);
        tri->gu_dx = texture_gradient(u_nx, tri->denom);
        tri->gu_dy = texture_gradient(u_ny, tri->denom);
        tri->gv_dx = texture_gradient(v_nx, tri->denom);
        tri->gv_dy = texture_gradient(v_ny, tri->denom);
        tri->gu_origin = plane_value_exact(v[0].u, u_nx, u_ny, tri->denom, tri->x_min, tri->y_min,
                                           v[0].x, v[0].y);
        tri->gv_origin = plane_value_exact(v[0].v, v_nx, v_ny, tri->denom, tri->x_min, tri->y_min,
                                           v[0].x, v[0].y);
    }
    return true;
}

// 8.8 attribute value at a pixel centre.
static s32 plane_value(s32 base, s32 gx, s32 gy, s32 x, s32 y, s32 ax, s32 ay) {
    s32 dx = 2 * x + 1 - 2 * ax;
    s32 dy = 2 * y + 1 - 2 * ay;
    s64 delta = (s64)gx * dx + (s64)gy * dy;
    return base * 256 + (s32)(delta >> 1);
}

// 16.16 texture coordinate at the span's first pixel. Textured polygons are
// sampled at the pixel's integer position, not its centre: a reference image for
// PeterLemon's RenderTexturePolygon15BPP
// (roms/tests/PeterLemon-PSX/GPU/16BPP/RenderTexturePolygon/15BPP) maps a
// 48-pixel-tall triangle to 64 texture rows and draws texel row 62 at y = 79,
// while the centre evaluation lands on row 63 and drops the 16 pixels the
// reference draws. ps1_docs/ does not state where the hardware samples a polygon
// texcoord; the reference image pins it. Stepping from the exact value at the
// triangle's top-left corner reproduces the hardware span walker, which grows
// the gradient-truncation error from the top scanline and the left edge.
// ps1_docs/gpu/render-polygon-commands.md
// ps1_docs/gpu/rendering-attributes.md
static s64 span_texture_start(s64 origin, s64 gx, s64 gy, s32 x, s32 y, s32 x_min, s32 y_min) {
    return origin + gx * (s64)(x - x_min) + gy * (s64)(y - y_min);
}

static u16 blend_semi(u16 back, u16 front, u32 mode) {
    u32 br = back & 0x1F;
    u32 bg = (back >> 5) & 0x1F;
    u32 bb = (back >> 10) & 0x1F;
    u32 fr = front & 0x1F;
    u32 fg = (front >> 5) & 0x1F;
    u32 fb = (front >> 10) & 0x1F;

    u32 r = 0;
    u32 g = 0;
    u32 b = 0;
    switch (mode) {
    case 0:
        r = (br + fr) >> 1;
        g = (bg + fg) >> 1;
        b = (bb + fb) >> 1;
        break;
    case 1:
        r = (u32)min_s32((s32)(br + fr), 31);
        g = (u32)min_s32((s32)(bg + fg), 31);
        b = (u32)min_s32((s32)(bb + fb), 31);
        break;
    case 2:
        r = br > fr ? br - fr : 0;
        g = bg > fg ? bg - fg : 0;
        b = bb > fb ? bb - fb : 0;
        break;
    default:
        r = (u32)min_s32((s32)(br + (fr >> 2)), 31);
        g = (u32)min_s32((s32)(bg + (fg >> 2)), 31);
        b = (u32)min_s32((s32)(bb + (fb >> 2)), 31);
        break;
    }
    return (u16)(r | (g << 5) | (b << 10));
}

template <int FlatMode, int DitherMode, int SemiMode>
static void write_span_untextured_t(SpanParams const& p) {
    // Mode parameters follow write_span_textured_t: -1 keeps the runtime
    // flag, 0 forces it off, 1 forces it on. SemiMode 1-4 selects the blend
    // mode directly (SemiMode-1) so the per-pixel blend switch compiles away.
    bool flat = FlatMode >= 0 ? (FlatMode != 0) : p.flat;
    bool dither = DitherMode >= 0 ? (DitherMode != 0) : p.dither;
    bool semi = SemiMode >= 0 ? (SemiMode != 0) : p.semi;
    // The common case carries no dither, blend, mask, or tag. Split it out so
    // the inner loop is a plain store walk instead of four per-pixel branches.
    if (!dither && !semi && !p.mask_check && !p.mask_set && !p.tag_dst) {
        if (flat) {
            u16 color = (u16)(((u32)p.r >> 3) | (((u32)p.g >> 3) << 5) | (((u32)p.b >> 3) << 10));
            s32 i = 0;
#if defined(_M_X64) || defined(__SSE2__)
            __m128i fill = _mm_set1_epi16((short)color);
            for (; i + 7 < p.count; i += 8) {
                _mm_storeu_si128((__m128i*)(p.dst + i), fill);
            }
#endif
            u32 pair = (u32)color | ((u32)color << 16);
            u64 quad = (u64)pair | ((u64)pair << 32);
            for (; i + 3 < p.count; i += 4) {
                mem_copy(p.dst + i, &quad, (iz)sizeof(quad));
            }
            for (; i + 1 < p.count; i += 2) {
                mem_copy(p.dst + i, &pair, (iz)sizeof(pair));
            }
            if (i < p.count) {
                p.dst[i] = color;
            }
            return;
        }
        s32 r = p.r;
        s32 g = p.g;
        s32 b = p.b;
        for (s32 i = 0; i < p.count; i++) {
            u16 color = (u16)((clamp_u8(r >> 8) >> 3) | ((clamp_u8(g >> 8) >> 3) << 5) |
                              ((clamp_u8(b >> 8) >> 3) << 10));
            p.dst[i] = color;
            r += p.dr;
            g += p.dg;
            b += p.db;
        }
        return;
    }

    s32 r = p.r;
    s32 g = p.g;
    s32 b = p.b;
    for (s32 i = 0; i < p.count; i++) {
        u32 cr = flat ? (u32)r : clamp_u8(r >> 8);
        u32 cg = flat ? (u32)g : clamp_u8(g >> 8);
        u32 cb = flat ? (u32)b : clamp_u8(b >> 8);

        if (dither) {
            iz d = (iz)((p.y & 3) * 4 + ((p.x + (u32)i) & 3));
            cr = clamp_u8((s32)cr + DITHER[d]);
            cg = clamp_u8((s32)cg + DITHER[d]);
            cb = clamp_u8((s32)cb + DITHER[d]);
        }

        u16 front = (u16)((cr >> 3) | ((cg >> 3) << 5) | ((cb >> 3) << 10));
        u16 back = p.dst[i];
        u16 out;
        if constexpr (SemiMode > 0) {
            out = blend_semi(back, front, (u32)(SemiMode - 1));
        } else if constexpr (SemiMode == 0) {
            out = front;
        } else {
            out = semi ? blend_semi(back, front, p.semi_mode) : front;
        }
        if (p.mask_check) {
            out = (back & 0x8000) ? back : out;
        }
        if (p.mask_set) {
            out |= 0x8000;
        }
        p.dst[i] = out;
        if (p.tag_dst) {
            p.tag_dst[i] = p.tag;
        }

        r += p.dr;
        g += p.dg;
        b += p.db;
    }
}

static void write_span_untextured(SpanParams const& p) {
    if (!p.mask_check && !p.mask_set && !p.tag_dst) {
        int semi = p.semi ? (int)(p.semi_mode & 3u) + 1 : 0;
#define WRITE_UNTEXTURED(FlatMode, DitherMode)                                                     \
    switch (semi) {                                                                                \
    case 0:                                                                                        \
        write_span_untextured_t<FlatMode, DitherMode, 0>(p);                                       \
        break;                                                                                     \
    case 1:                                                                                        \
        write_span_untextured_t<FlatMode, DitherMode, 1>(p);                                       \
        break;                                                                                     \
    case 2:                                                                                        \
        write_span_untextured_t<FlatMode, DitherMode, 2>(p);                                       \
        break;                                                                                     \
    case 3:                                                                                        \
        write_span_untextured_t<FlatMode, DitherMode, 3>(p);                                       \
        break;                                                                                     \
    default:                                                                                       \
        write_span_untextured_t<FlatMode, DitherMode, 4>(p);                                       \
        break;                                                                                     \
    }
        if (p.flat && p.dither) {
            WRITE_UNTEXTURED(1, 1)
        } else if (p.flat) {
            WRITE_UNTEXTURED(1, 0)
        } else if (p.dither) {
            WRITE_UNTEXTURED(0, 1)
        } else {
            WRITE_UNTEXTURED(0, 0)
        }
#undef WRITE_UNTEXTURED
        return;
    }
    write_span_untextured_t<-1, -1, -1>(p);
}

template <u32 Depth, bool Plain, bool Flat, bool Window, int RawMode = -1, int SemiMode = -1,
          int DitherMode = -1, int MaskMode = -1, int TagMode = -1>
static void write_span_textured_t(SpanParams const& p) {
    // A four-bit CLUT is 16 entries. Loading it once per span keeps the
    // dependent pixel lookup in L1 instead of walking VRAM for every texel.
    u16 clut[16] = {};
    if constexpr (Depth == 0) {
        iz base = (iz)(p.tex.clut_y & (RASTER_HEIGHT - 1)) * RASTER_WIDTH;
        for (u32 i = 0; i < 16; i++) {
            clut[i] = p.tex.vram[base + ((((u32)p.tex.clut_x + i) & (RASTER_WIDTH - 1)))];
        }
    }

    s32 r = p.r;
    s32 g = p.g;
    s32 b = p.b;
    (void)r;
    (void)g;
    (void)b;
    s64 u = p.u;
    s64 v = p.v;
    for (s32 i = 0; i < p.count; i++) {
        u16 texel;
        if constexpr (Depth == 0) {
            texel = sample_texel_4bpp_cached<Window>(p.tex, clut, (s32)(u >> 16), (s32)(v >> 16));
        } else {
            texel = sample_texel_depth<Depth, Window>(p.tex, (s32)(u >> 16), (s32)(v >> 16));
        }
        if (texel != 0) {
            u32 tr8 = expand5(texel & 0x1F);
            u32 tg8 = expand5((texel >> 5) & 0x1F);
            u32 tb8 = expand5((texel >> 10) & 0x1F);

            if constexpr (Plain) {
                u32 cr = Flat ? (u32)p.r : clamp_u8(r >> 8);
                u32 cg = Flat ? (u32)p.g : clamp_u8(g >> 8);
                u32 cb = Flat ? (u32)p.b : clamp_u8(b >> 8);
                tr8 = (tr8 * cr) >> 7;
                tg8 = (tg8 * cg) >> 7;
                tb8 = (tb8 * cb) >> 7;
                tr8 = tr8 > 255 ? 255 : tr8;
                tg8 = tg8 > 255 ? 255 : tg8;
                tb8 = tb8 > 255 ? 255 : tb8;
                p.dst[i] =
                    (u16)((tr8 >> 3) | ((tg8 >> 3) << 5) | ((tb8 >> 3) << 10) | (texel & 0x8000));
            } else {
                constexpr bool RAW_RUNTIME = RawMode < 0;
                constexpr bool SEMI_RUNTIME = SemiMode < 0;
                constexpr bool DITHER_RUNTIME = DitherMode < 0;
                constexpr bool MASK_RUNTIME = MaskMode < 0;
                constexpr bool TAG_RUNTIME = TagMode < 0;
                bool raw = RAW_RUNTIME ? p.raw : (RawMode != 0);
                bool semi = SEMI_RUNTIME ? p.semi : (SemiMode != 0);
                bool dither = DITHER_RUNTIME ? p.dither : (DitherMode != 0);
                bool mask_check = MASK_RUNTIME ? p.mask_check : (MaskMode & 1) != 0;
                bool mask_set = MASK_RUNTIME ? p.mask_set : (MaskMode & 2) != 0;
                bool tag = TAG_RUNTIME ? (p.tag_dst != nullptr) : (TagMode != 0);

                if (!raw) {
                    u32 cr = Flat ? (u32)p.r : clamp_u8(r >> 8);
                    u32 cg = Flat ? (u32)p.g : clamp_u8(g >> 8);
                    u32 cb = Flat ? (u32)p.b : clamp_u8(b >> 8);
                    tr8 = (tr8 * cr) >> 7;
                    tg8 = (tg8 * cg) >> 7;
                    tb8 = (tb8 * cb) >> 7;
                    if (tr8 > 255) {
                        tr8 = 255;
                    }
                    if (tg8 > 255) {
                        tg8 = 255;
                    }
                    if (tb8 > 255) {
                        tb8 = 255;
                    }
                }

                if (dither) {
                    iz d = (iz)((p.y & 3) * 4 + ((p.x + (u32)i) & 3));
                    tr8 = clamp_u8((s32)tr8 + DITHER[d]);
                    tg8 = clamp_u8((s32)tg8 + DITHER[d]);
                    tb8 = clamp_u8((s32)tb8 + DITHER[d]);
                }

                u16 front = (u16)((tr8 >> 3) | ((tg8 >> 3) << 5) | ((tb8 >> 3) << 10));
                bool apply_semi = semi && (texel & 0x8000) != 0;
                u16 back = p.dst[i];
                u16 out = apply_semi ? blend_semi(back, front, p.semi_mode) : front;
                if (mask_check) {
                    out = (back & 0x8000) ? back : out;
                }
                if (mask_set) {
                    out |= 0x8000;
                } else {
                    out |= texel & 0x8000;
                }
                p.dst[i] = out;
                if (tag) {
                    p.tag_dst[i] = p.tag;
                }
            }
        }

        // Every pixel advances the ramp and the texcoord, including pixels whose
        // texel is zero, so a skipped texel cannot shift the rest of the span.
        u += p.du;
        v += p.dv;
        if constexpr (!Flat) {
            r += p.dr;
            g += p.dg;
            b += p.db;
        }
    }
}

static void write_span_textured_4bpp_flat(SpanParams const& p) {
    if (p.raw) {
        if (p.semi) {
            if (p.dither) {
                write_span_textured_t<0, false, true, false, 1, 1, 1, 0, 0>(p);
            } else {
                write_span_textured_t<0, false, true, false, 1, 1, 0, 0, 0>(p);
            }
        } else if (p.dither) {
            write_span_textured_t<0, false, true, false, 1, 0, 1, 0, 0>(p);
        } else {
            write_span_textured_t<0, false, true, false, 1, 0, 0, 0, 0>(p);
        }
    } else if (p.semi) {
        if (p.dither) {
            write_span_textured_t<0, false, true, false, 0, 1, 1, 0, 0>(p);
        } else {
            write_span_textured_t<0, false, true, false, 0, 1, 0, 0, 0>(p);
        }
    } else if (p.dither) {
        write_span_textured_t<0, false, true, false, 0, 0, 1, 0, 0>(p);
    } else {
        write_span_textured_t<0, false, true, false, 0, 0, 0, 0, 0>(p);
    }
}

template <u32 Depth, bool Plain, bool Flat>
static void write_span_textured_flags(SpanParams const& p, bool window) {
    if (window) {
        write_span_textured_t<Depth, Plain, Flat, true>(p);
    } else {
        write_span_textured_t<Depth, Plain, Flat, false>(p);
    }
}

static void write_span_textured(SpanParams const& p) {
    bool plain = !p.raw && !p.semi && !p.dither && !p.mask_check && !p.mask_set && !p.tag_dst;
    bool window =
        p.tex.mask_x != 0 || p.tex.mask_y != 0 || p.tex.offset_x != 0 || p.tex.offset_y != 0;
    if (!plain && p.tex.depth == 0 && p.flat && !window && !p.mask_check && !p.mask_set &&
        !p.tag_dst) {
        write_span_textured_4bpp_flat(p);
        return;
    }
#define WRITE_DEPTH(Depth)                                                                         \
    if (plain) {                                                                                   \
        if (p.flat) {                                                                              \
            write_span_textured_flags<Depth, true, true>(p, window);                               \
        } else {                                                                                   \
            write_span_textured_flags<Depth, true, false>(p, window);                              \
        }                                                                                          \
    } else if (p.flat) {                                                                           \
        write_span_textured_flags<Depth, false, true>(p, window);                                  \
    } else {                                                                                       \
        write_span_textured_flags<Depth, false, false>(p, window);                                 \
    }
    switch (p.tex.depth) {
    case 0:
        WRITE_DEPTH(0)
        break;
    case 1:
        WRITE_DEPTH(1)
        break;
    default:
        WRITE_DEPTH(2)
        break;
    }
#undef WRITE_DEPTH
}

// Emits one clipped scanline. `p` carries the primitive-wide flags and texture;
// this fills in the interpolation start point for the span.
template <bool Textured, bool Gouraud>
static void draw_span(SpanParams p, Triangle const& tri, u16* dst, u16* tag_dst, s32 left, s32 y,
                      s32 count) {
    p.dst = dst;
    p.tag_dst = tag_dst;
    p.count = count;
    p.x = left;
    p.y = y;

    if constexpr (Gouraud) {
        p.r = plane_value(tri.verts[0].r, tri.gr_dx, tri.gr_dy, left, y, tri.verts[0].x,
                          tri.verts[0].y);
        p.g = plane_value(tri.verts[0].g, tri.gg_dx, tri.gg_dy, left, y, tri.verts[0].x,
                          tri.verts[0].y);
        p.b = plane_value(tri.verts[0].b, tri.gb_dx, tri.gb_dy, left, y, tri.verts[0].x,
                          tri.verts[0].y);
        p.dr = tri.gr_dx;
        p.dg = tri.gg_dx;
        p.db = tri.gb_dx;
    } else {
        p.r = tri.verts[0].r;
        p.g = tri.verts[0].g;
        p.b = tri.verts[0].b;
        p.dr = 0;
        p.dg = 0;
        p.db = 0;
    }

    if constexpr (Textured) {
        p.u =
            span_texture_start(tri.gu_origin, tri.gu_dx, tri.gu_dy, left, y, tri.x_min, tri.y_min);
        p.v =
            span_texture_start(tri.gv_origin, tri.gv_dx, tri.gv_dy, left, y, tri.x_min, tri.y_min);
        p.du = tri.gu_dx;
        p.dv = tri.gv_dx;
        write_span_textured(p);
    } else {
        write_span_untextured(p);
    }
}

template <bool Textured, bool Gouraud>
static void draw_triangle_t(u16* vram, RasterState const* state, RasterPrim const* prim, iz i0,
                            iz i1, iz i2) {
    Triangle tri{};
    if (!setup_triangle<Textured, Gouraud>(state, prim, i0, i1, i2, &tri)) {
        return;
    }

    u32 tpage = effective_tpage(state, prim);
    TpageBits tpage_bits;
    tpage_bits.value = tpage;
    u32 semi_mode = (u32)tpage_bits.semi_mode;
    constexpr bool textured = Textured;
    bool raw = (prim->flags & PRIM_RAW) != 0;
    constexpr bool gouraud = Gouraud;
    bool dither = tpage_bits.dither != 0 && (gouraud || (textured && !raw));
    bool semi = (prim->flags & PRIM_SEMI) != 0;
    TextureInfo tex{};
    if (textured) {
        tex = make_texture(vram, tpage, prim->clut, state->tex_window.value);
    }

    RasterVertexEx v[3] = {tri.verts[0], tri.verts[1], tri.verts[2]};
    // Orient the edges so the interior is on the positive side of all three.
    if (edge_function(v[0], v[1], v[2].x, v[2].y) < 0) {
        RasterVertexEx tmp = v[1];
        v[1] = v[2];
        v[2] = tmp;
    }

    s32 tri_left = min_s32(v[0].x, min_s32(v[1].x, v[2].x));
    s32 tri_right = max_s32(v[0].x, max_s32(v[1].x, v[2].x));
    s32 tri_top = min_s32(v[0].y, min_s32(v[1].y, v[2].y));
    s32 tri_bottom = max_s32(v[0].y, max_s32(v[1].y, v[2].y));

    // The lower-right extent is exclusive: a polygon covers up to, not including,
    // its maximum coordinate.
    s32 x_begin = max_s32(tri_left, max_s32(state->area_left, 0));
    s32 x_end = min_s32(tri_right - 1, min_s32(state->area_right, RASTER_WIDTH - 1));
    s32 y_begin = max_s32(tri_top, max_s32(state->area_top, 0));
    s32 y_end = min_s32(tri_bottom - 1, min_s32(state->area_bottom, RASTER_HEIGHT - 1));
    if (x_begin > x_end || y_begin > y_end) {
        return;
    }

    SpanParams span{
        .flat = !gouraud,
        .dither = dither,
        .semi = semi,
        .mask_set = state->mask_set != 0,
        .mask_check = state->mask_check != 0,
        .semi_mode = semi_mode,
        .tex = tex,
        .raw = raw,
        .tag = state->tag,
    };

    for (s32 y = y_begin; y <= y_end; y++) {
        if (!row_enabled(state, y)) {
            continue;
        }
        // A triangle's covered pixels form one run per scanline, so the ends of
        // the run are the first and last pixels the rule accepts.
        s32 left = x_begin;
        while (left <= x_end && !pixel_covered(v, left, y)) {
            left++;
        }
        if (left > x_end) {
            continue;
        }
        s32 right = x_end;
        while (right > left && !pixel_covered(v, right, y)) {
            right--;
        }

        u16* dst = vram + (iz)y * RASTER_WIDTH + left;
        u16* tag_dst = state->tags ? state->tags + (iz)y * RASTER_WIDTH + left : nullptr;
        draw_span<Textured, Gouraud>(span, tri, dst, tag_dst, left, y, right - left + 1);
    }
}

static void draw_triangle(u16* vram, RasterState const* state, RasterPrim const* prim, iz i0, iz i1,
                          iz i2) {
    bool textured = (prim->flags & PRIM_TEXTURED) != 0;
    bool gouraud = (prim->flags & PRIM_GOURAUD) != 0;
    if (textured && gouraud) {
        draw_triangle_t<true, true>(vram, state, prim, i0, i1, i2);
    } else if (textured) {
        draw_triangle_t<true, false>(vram, state, prim, i0, i1, i2);
    } else if (gouraud) {
        draw_triangle_t<false, true>(vram, state, prim, i0, i1, i2);
    } else {
        draw_triangle_t<false, false>(vram, state, prim, i0, i1, i2);
    }
}

static void draw_rect(u16* vram, RasterState const* state, RasterPrim const* prim) {
    s32 x0 = prim->verts[0].x + state->offset_x;
    s32 y0 = prim->verts[0].y + state->offset_y;
    s32 w = (s32)prim->size_x;
    s32 h = (s32)prim->size_y;
    if (w <= 0 || h <= 0) {
        return;
    }

    s32 left = max_s32(x0, max_s32(state->area_left, 0));
    s32 right = min_s32(x0 + w, min_s32(state->area_right + 1, RASTER_WIDTH));
    s32 top = max_s32(y0, max_s32(state->area_top, 0));
    s32 bottom = min_s32(y0 + h, min_s32(state->area_bottom + 1, RASTER_HEIGHT));
    if (left >= right || top >= bottom) {
        return;
    }

    bool textured = (prim->flags & PRIM_TEXTURED) != 0;
    bool raw = (prim->flags & PRIM_RAW) != 0;
    bool semi = (prim->flags & PRIM_SEMI) != 0;
    bool flip_x = (prim->flags & PRIM_FLIP_X) != 0;
    bool flip_y = (prim->flags & PRIM_FLIP_Y) != 0;
    u32 tpage = state->tpage.value;
    u32 semi_mode = (u32)state->tpage.semi_mode;
    TextureInfo tex{};
    if (textured) {
        tex = make_texture(vram, tpage, prim->clut, state->tex_window.value);
    }

    SpanParams span{
        .flat = true,
        .dither = false,
        .semi = semi,
        .mask_set = state->mask_set != 0,
        .mask_check = state->mask_check != 0,
        .semi_mode = semi_mode,
        .r = prim->verts[0].r,
        .g = prim->verts[0].g,
        .b = prim->verts[0].b,
        .dr = 0,
        .dg = 0,
        .db = 0,
        .tex = tex,
        .raw = raw,
        .tag = state->tag,
    };

    for (s32 y = top; y < bottom; y++) {
        if (!row_enabled(state, y)) {
            continue;
        }
        span.dst = vram + (iz)y * RASTER_WIDTH + left;
        span.tag_dst = state->tags ? state->tags + (iz)y * RASTER_WIDTH + left : nullptr;
        span.count = right - left;
        span.x = left;
        span.y = y;
        if (textured) {
            s32 u = (s32)prim->verts[0].u + (flip_x ? -(left - x0) : (left - x0));
            s32 v = (s32)prim->verts[0].v + (flip_y ? -(y - y0) : (y - y0));
            span.u = (s64)u << 16;
            span.v = (s64)v << 16;
            span.du = flip_x ? -65536 : 65536;
            span.dv = 0;
            write_span_textured(span);
        } else {
            write_span_untextured(span);
        }
    }
}

static s32 abs_s32(s32 value) { return value < 0 ? -value : value; }

void raster_draw_line(u16* vram, RasterState const* state, s32 x0, s32 y0, s32 x1, s32 y1,
                      u32 color0, u32 color1, bool gouraud, bool semi) {
    if (!vram || !state) {
        return;
    }

    x0 += state->offset_x;
    y0 += state->offset_y;
    x1 += state->offset_x;
    y1 += state->offset_y;

    s32 dx = abs_s32(x1 - x0);
    s32 dy = abs_s32(y1 - y0);
    // ps1_docs/gpu/render-line-commands.md: lines beyond these spans are not
    // rendered.
    if (dx > 1023 || dy > 511) {
        return;
    }

    s32 left = max_s32(state->area_left, 0);
    s32 right = min_s32(state->area_right + 1, RASTER_WIDTH);
    s32 top = max_s32(state->area_top, 0);
    s32 bottom = min_s32(state->area_bottom + 1, RASTER_HEIGHT);

    Gp0WordBits color0_bits;
    color0_bits.value = color0;
    Gp0WordBits color1_bits;
    color1_bits.value = color1;
    s32 r0 = (s32)(u32)color0_bits.red;
    s32 g0 = (s32)(u32)color0_bits.green;
    s32 b0 = (s32)(u32)color0_bits.blue;
    s32 r1 = (s32)(u32)color1_bits.red;
    s32 g1 = (s32)(u32)color1_bits.green;
    s32 b1 = (s32)(u32)color1_bits.blue;
    bool dither = state->tpage.dither != 0;
    u32 semi_mode = (u32)state->tpage.semi_mode;

    s32 step_x = x0 < x1 ? 1 : -1;
    s32 step_y = y0 < y1 ? 1 : -1;
    s32 delta_x = dx;
    s32 delta_y = -dy;
    s32 err = delta_x + delta_y;
    s32 steps = delta_x > -delta_y ? delta_x : -delta_y;

    for (s32 i = 0;; i++) {
        if (x0 >= left && x0 < right && y0 >= top && y0 < bottom && row_enabled(state, y0)) {
            s32 r = gouraud ? r0 + ((r1 - r0) * i) / (steps > 0 ? steps : 1) : r0;
            s32 g = gouraud ? g0 + ((g1 - g0) * i) / (steps > 0 ? steps : 1) : g0;
            s32 b = gouraud ? b0 + ((b1 - b0) * i) / (steps > 0 ? steps : 1) : b0;
            if (dither) {
                iz d = (iz)((y0 & 3) * 4 + (x0 & 3));
                r = (s32)clamp_u8(r + DITHER[d]);
                g = (s32)clamp_u8(g + DITHER[d]);
                b = (s32)clamp_u8(b + DITHER[d]);
            }
            u16* dst = vram + (iz)y0 * RASTER_WIDTH + x0;
            if (state->mask_check == 0 || (dst[0] & 0x8000) == 0) {
                u16 color = (u16)(((u32)r >> 3) | (((u32)g >> 3) << 5) | (((u32)b >> 3) << 10));
                if (semi) {
                    color = blend_semi(dst[0], color, semi_mode);
                }
                if (state->mask_set != 0) {
                    color |= 0x8000;
                }
                dst[0] = color;
                if (state->tags) {
                    state->tags[(iz)y0 * RASTER_WIDTH + x0] = state->tag;
                }
            }
        }

        if (x0 == x1 && y0 == y1) {
            break;
        }
        s32 e2 = 2 * err;
        if (e2 >= delta_y) {
            err += delta_y;
            x0 += step_x;
        }
        if (e2 <= delta_x) {
            err += delta_x;
            y0 += step_y;
        }
    }
}

void raster_draw(u16* vram, RasterState const* state, RasterPrim const* prim) {
    if (!vram || !state || !prim) {
        return;
    }

    switch (prim->kind) {
    case PrimKind::Triangle: {
        RasterVertexEx verts[3];
        for (iz i = 0; i < 3; i++) {
            verts[i].x = prim->verts[i].x + state->offset_x;
            verts[i].y = prim->verts[i].y + state->offset_y;
        }
        if (!triangle_edges_ok(verts)) {
            return;
        }
        draw_triangle(vram, state, prim, 0, 1, 2);
        break;
    }
    case PrimKind::Quad: {
        RasterVertexEx verts[4];
        for (iz i = 0; i < 4; i++) {
            verts[i].x = prim->verts[i].x + state->offset_x;
            verts[i].y = prim->verts[i].y + state->offset_y;
        }
        if (!quad_edges_ok(verts)) {
            return;
        }
        draw_triangle(vram, state, prim, 0, 1, 2);
        draw_triangle(vram, state, prim, 1, 2, 3);
        break;
    }
    case PrimKind::Rect:
        draw_rect(vram, state, prim);
        break;
    }
}
