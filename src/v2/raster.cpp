#include "raster.h"

// The rasterizer targets the hardware frame buffer directly.
// ps1_docs/gpu/video-memory-vram.md
inline constexpr s32 RASTER_WIDTH = 1024;
inline constexpr s32 RASTER_HEIGHT = 512;

// ps1_docs/gpu/misc.md: 24-bit to 15-bit dither offsets, indexed by (y & 3, x & 3).
static const s8 DITHER[16] = {
    -4, 0, -3, 1, 2, -2, 3, -1, -3, 1, -4, 0, 3, -1, 2, -2,
};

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
    s32 gu_dx;
    s32 gv_dx;
    s32 gu_dy;
    s32 gv_dy;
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
    u32 depth;
    bool aliased;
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
        return (state->tpage & ~0x1FFu) | ((u32)prim->tpage & 0x1FFu);
    }
    return state->tpage;
}

static TextureInfo make_texture(u16 const* vram, u32 tpage, u16 clut, u32 tex_window) {
    TextureInfo tex{};
    tex.vram = vram;
    tex.page_x = (s32)((tpage & 0xF) * 64);
    tex.page_y = (s32)(((tpage >> 4) & 1) * 256);
    tex.depth = (tpage >> 7) & 3;
    tex.clut_x = (s32)((clut & 0x3F) * 16);
    tex.clut_y = (s32)((clut >> 6) & 0x1FF);
    tex.mask_x = (s32)(tex_window & 0x1F);
    tex.mask_y = (s32)((tex_window >> 5) & 0x1F);
    tex.offset_x = (s32)((tex_window >> 10) & 0x1F);
    tex.offset_y = (s32)((tex_window >> 15) & 0x1F);
    return tex;
}

// ps1_docs/gpu/rendering-attributes.md: texture window mask/offset in 8-pixel
// units, followed by per-axis VRAM wrapping.
static u16 sample_texel(TextureInfo const& tex, s32 u, s32 v) {
    u &= 0xFF;
    v &= 0xFF;
    u = (u & ~(tex.mask_x * 8)) | ((tex.offset_x & tex.mask_x) * 8);
    v = (v & ~(tex.mask_y * 8)) | ((tex.offset_y & tex.mask_y) * 8);

    if (tex.depth == 0) {
        s32 tx = (tex.page_x + (u >> 2)) & (RASTER_WIDTH - 1);
        s32 ty = (tex.page_y + v) & (RASTER_HEIGHT - 1);
        u16 word = tex.vram[(iz)ty * RASTER_WIDTH + tx];
        u32 index = (word >> ((u & 3) * 4)) & 0xF;
        s32 cx = (tex.clut_x + (s32)index) & (RASTER_WIDTH - 1);
        s32 cy = tex.clut_y & (RASTER_HEIGHT - 1);
        return tex.vram[(iz)cy * RASTER_WIDTH + cx];
    }
    if (tex.depth == 1) {
        s32 tx = (tex.page_x + (u >> 1)) & (RASTER_WIDTH - 1);
        s32 ty = (tex.page_y + v) & (RASTER_HEIGHT - 1);
        u16 word = tex.vram[(iz)ty * RASTER_WIDTH + tx];
        u32 index = (word >> ((u & 1) * 8)) & 0xFF;
        s32 cx = (tex.clut_x + (s32)index) & (RASTER_WIDTH - 1);
        s32 cy = tex.clut_y & (RASTER_HEIGHT - 1);
        return tex.vram[(iz)cy * RASTER_WIDTH + cx];
    }

    s32 tx = (tex.page_x + u) & (RASTER_WIDTH - 1);
    s32 ty = (tex.page_y + v) & (RASTER_HEIGHT - 1);
    return tex.vram[(iz)ty * RASTER_WIDTH + tx];
}

static u32 expand5(u32 value) { return (value << 3) | (value >> 2); }

// A texture page or CLUT may overlap the primitive's destination. The common
// disjoint case is the vector-friendly path; the overlapping case keeps the
// per-pixel read-before-write order.
static bool texture_overlaps_dest(TextureInfo const& tex, s32 left, s32 top, s32 right,
                                  s32 bottom) {
    if (tex.page_x < right && tex.page_x + 256 > left && tex.page_y < bottom &&
        tex.page_y + 256 > top) {
        return true;
    }
    if (tex.depth < 2 && tex.clut_x < right && tex.clut_x + 256 > left && tex.clut_y < bottom &&
        tex.clut_y + 1 > top) {
        return true;
    }
    return false;
}

static u16 sample_texel_ordered(TextureInfo const& tex, s32 u, s32 v) {
    return sample_texel(tex, u, v);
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

// Polygon edges are walked in exact integer arithmetic. The left bound is the
// floor of the edge position; the right bound is exclusive and drops one more
// when a slanted edge lands exactly on an integer. Vertical edges stay exact.
// https://psx.wiki/tests/gpu-rasterization/
static s32 floor_div_s32(s32 a, s32 b) {
    DCHECK(b > 0);
    s32 q = a / b;
    if ((a % b) < 0) {
        q--;
    }
    return q;
}

static s32 edge_floor(s32 x0, s32 y0, s32 dx, s32 dy, s32 y) {
    DCHECK(dy > 0);
    return x0 + floor_div_s32(dx * (y - y0), dy);
}

static s32 edge_bound(s32 x0, s32 y0, s32 dx, s32 dy, s32 y) {
    if (dx == 0 || y == y0) {
        return x0;
    }
    DCHECK(dy > 0);
    s32 a = dx * (y - y0);
    s32 q = floor_div_s32(a, dy);
    // A right-descending edge truncates just below an exact crossing and drops
    // that pixel; a left-descending edge keeps it.
    return x0 + q - (dx > 0 && a == q * dy ? 1 : 0);
}

static s32 gradient_x(s32 a0, s32 a1, s32 a2, RasterVertexEx const* v, s32 denom) {
    s64 num = (s64)(a0 - a2) * (v[1].y - v[2].y) - (s64)(a1 - a2) * (v[0].y - v[2].y);
    return (s32)((num * 256) / denom);
}

static s32 gradient_y(s32 a0, s32 a1, s32 a2, RasterVertexEx const* v, s32 denom) {
    s64 num = (s64)(a1 - a2) * (v[0].x - v[2].x) - (s64)(a0 - a2) * (v[1].x - v[2].x);
    return (s32)((num * 256) / denom);
}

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

    tri->gr_dx = gradient_x(v[0].r, v[1].r, v[2].r, v, tri->denom);
    tri->gg_dx = gradient_x(v[0].g, v[1].g, v[2].g, v, tri->denom);
    tri->gb_dx = gradient_x(v[0].b, v[1].b, v[2].b, v, tri->denom);
    tri->gr_dy = gradient_y(v[0].r, v[1].r, v[2].r, v, tri->denom);
    tri->gg_dy = gradient_y(v[0].g, v[1].g, v[2].g, v, tri->denom);
    tri->gb_dy = gradient_y(v[0].b, v[1].b, v[2].b, v, tri->denom);
    tri->gu_dx = gradient_x(v[0].u, v[1].u, v[2].u, v, tri->denom);
    tri->gv_dx = gradient_x(v[0].v, v[1].v, v[2].v, v, tri->denom);
    tri->gu_dy = gradient_y(v[0].u, v[1].u, v[2].u, v, tri->denom);
    tri->gv_dy = gradient_y(v[0].v, v[1].v, v[2].v, v, tri->denom);
    return true;
}

// 8.8 attribute value at a pixel centre.
static s32 plane_value(s32 base, s32 gx, s32 gy, s32 x, s32 y, s32 ax, s32 ay) {
    s32 dx = 2 * x + 1 - 2 * ax;
    s32 dy = 2 * y + 1 - 2 * ay;
    s64 delta = (s64)gx * dx + (s64)gy * dy;
    return base * 256 + (s32)(delta >> 1);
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

static void write_span_untextured(u16* dst, s32 count, bool flat, s32 r, s32 g, s32 b, s32 dr,
                                  s32 dg, s32 db, bool dither, u32 x, u32 y, u32 semi_mode,
                                  bool semi, bool mask_set, bool mask_check) {
    for (s32 i = 0; i < count; i++) {
        u32 cr = flat ? (u32)r : clamp_u8(r >> 8);
        u32 cg = flat ? (u32)g : clamp_u8(g >> 8);
        u32 cb = flat ? (u32)b : clamp_u8(b >> 8);

        if (dither) {
            iz d = (iz)((y & 3) * 4 + ((x + (u32)i) & 3));
            cr = clamp_u8((s32)cr + DITHER[d]);
            cg = clamp_u8((s32)cg + DITHER[d]);
            cb = clamp_u8((s32)cb + DITHER[d]);
        }

        u16 front = (u16)((cr >> 3) | ((cg >> 3) << 5) | ((cb >> 3) << 10));
        u16 back = dst[i];
        u16 out = semi ? blend_semi(back, front, semi_mode) : front;
        if (mask_check) {
            out = (back & 0x8000) ? back : out;
        }
        if (mask_set) {
            out |= 0x8000;
        }
        dst[i] = out;

        r += dr;
        g += dg;
        b += db;
    }
}

static void write_span_textured(u16* dst, s32 count, bool flat, s32 r, s32 g, s32 b, s32 dr,
                                s32 dg, s32 db, s32 u, s32 v, s32 du, s32 dv,
                                TextureInfo const& tex, bool raw, bool semi, u32 semi_mode,
                                bool dither, u32 x, u32 y, bool mask_set, bool mask_check) {
    for (s32 i = 0; i < count; i++) {
        u16 texel = tex.aliased ? sample_texel_ordered(tex, u >> 8, v >> 8)
                                : sample_texel(tex, u >> 8, v >> 8);
        u += du;
        v += dv;

        if (texel == 0) {
            continue;
        }

        u32 tr8 = expand5(texel & 0x1F);
        u32 tg8 = expand5((texel >> 5) & 0x1F);
        u32 tb8 = expand5((texel >> 10) & 0x1F);

        if (!raw) {
            u32 cr = flat ? (u32)r : clamp_u8(r >> 8);
            u32 cg = flat ? (u32)g : clamp_u8(g >> 8);
            u32 cb = flat ? (u32)b : clamp_u8(b >> 8);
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
            iz d = (iz)((y & 3) * 4 + ((x + (u32)i) & 3));
            tr8 = clamp_u8((s32)tr8 + DITHER[d]);
            tg8 = clamp_u8((s32)tg8 + DITHER[d]);
            tb8 = clamp_u8((s32)tb8 + DITHER[d]);
        }

        u16 front = (u16)((tr8 >> 3) | ((tg8 >> 3) << 5) | ((tb8 >> 3) << 10));
        bool apply_semi = semi && (texel & 0x8000) != 0;
        u16 back = dst[i];
        u16 out = apply_semi ? blend_semi(back, front, semi_mode) : front;
        if (mask_check) {
            out = (back & 0x8000) ? back : out;
        }
        if (mask_set) {
            out |= 0x8000;
        } else {
            out |= texel & 0x8000;
        }
        dst[i] = out;

        r += dr;
        g += dg;
        b += db;
    }
}

static void draw_triangle(u16* vram, RasterState const* state, RasterPrim const* prim, iz i0,
                          iz i1, iz i2) {
    Triangle tri{};
    if (!setup_triangle(state, prim, i0, i1, i2, &tri)) {
        return;
    }

    u32 tpage = effective_tpage(state, prim);
    u32 semi_mode = (tpage >> 5) & 3;
    bool textured = (prim->flags & PRIM_TEXTURED) != 0;
    bool raw = (prim->flags & PRIM_RAW) != 0;
    bool gouraud = (prim->flags & PRIM_GOURAUD) != 0;
    bool dither = (tpage & (1u << 9)) != 0 && (gouraud || (textured && !raw));
    bool semi = (prim->flags & PRIM_SEMI) != 0;
    TextureInfo tex{};
    if (textured) {
        tex = make_texture(vram, tpage, prim->clut, state->tex_window);
        s32 min_x = min_s32(tri.verts[0].x, min_s32(tri.verts[1].x, tri.verts[2].x));
        s32 max_x = max_s32(tri.verts[0].x, max_s32(tri.verts[1].x, tri.verts[2].x));
        s32 min_y = min_s32(tri.verts[0].y, min_s32(tri.verts[1].y, tri.verts[2].y));
        s32 max_y = max_s32(tri.verts[0].y, max_s32(tri.verts[1].y, tri.verts[2].y));
        tex.aliased = texture_overlaps_dest(tex, min_x, min_y, max_x + 1, max_y + 1);
    }

    RasterVertexEx sorted[3] = {tri.verts[0], tri.verts[1], tri.verts[2]};
    for (iz i = 0; i < 3; i++) {
        for (iz j = i + 1; j < 3; j++) {
            bool swap = sorted[j].y < sorted[i].y ||
                        (sorted[j].y == sorted[i].y && sorted[j].x < sorted[i].x);
            if (swap) {
                RasterVertexEx tmp = sorted[i];
                sorted[i] = sorted[j];
                sorted[j] = tmp;
            }
        }
    }

    s32 y0 = sorted[0].y;
    s32 y1 = sorted[1].y;
    s32 y2 = sorted[2].y;
    if (y0 == y2) {
        return;
    }

    s32 long_dx = sorted[2].x - sorted[0].x;
    s32 short1_dx = sorted[1].x - sorted[0].x;
    s32 short2_dx = sorted[2].x - sorted[1].x;

    s32 y_begin = max_s32(y0, max_s32(state->area_top, 0));
    s32 y_end =
        min_s32(y2 - 1, min_s32(state->area_bottom, RASTER_HEIGHT - 1));
    if (y_begin > y_end) {
        return;
    }

    for (s32 y = y_begin; y <= y_end; y++) {
        s32 long_floor = edge_floor(sorted[0].x, y0, long_dx, y2 - y0, y);
        s32 long_bound = edge_bound(sorted[0].x, y0, long_dx, y2 - y0, y);

        s32 short_floor;
        s32 short_bound;
        if (y < y1) {
            short_floor = edge_floor(sorted[0].x, y0, short1_dx, y1 - y0, y);
            short_bound = edge_bound(sorted[0].x, y0, short1_dx, y1 - y0, y);
        } else {
            short_floor = edge_floor(sorted[1].x, y1, short2_dx, y2 - y1, y);
            short_bound = edge_bound(sorted[1].x, y1, short2_dx, y2 - y1, y);
        }

        s32 left = min_s32(long_floor, short_floor);
        s32 right = max_s32(long_bound, short_bound);

        left = max_s32(left, max_s32(state->area_left, 0));
        right = min_s32(right, min_s32(state->area_right + 1, RASTER_WIDTH));

        if (left < right) {
            s32 count = right - left;
            u16* dst = vram + (iz)y * RASTER_WIDTH + left;

            if (textured) {
                s32 u = plane_value(tri.verts[0].u, tri.gu_dx, tri.gu_dy, left, y,
                                    tri.verts[0].x, tri.verts[0].y);
                s32 v = plane_value(tri.verts[0].v, tri.gv_dx, tri.gv_dy, left, y,
                                    tri.verts[0].x, tri.verts[0].y);
                if (!gouraud) {
                    write_span_textured(dst, count, true, tri.verts[0].r, tri.verts[0].g,
                                        tri.verts[0].b, 0, 0, 0, u, v, tri.gu_dx, tri.gv_dx,
                                        tex, raw, semi, semi_mode, dither, (u32)left, (u32)y,
                                        state->mask_set != 0, state->mask_check != 0);
                } else {
                    s32 r = plane_value(tri.verts[0].r, tri.gr_dx, tri.gr_dy, left, y,
                                        tri.verts[0].x, tri.verts[0].y);
                    s32 g = plane_value(tri.verts[0].g, tri.gg_dx, tri.gg_dy, left, y,
                                        tri.verts[0].x, tri.verts[0].y);
                    s32 b = plane_value(tri.verts[0].b, tri.gb_dx, tri.gb_dy, left, y,
                                        tri.verts[0].x, tri.verts[0].y);
                    write_span_textured(dst, count, false, r, g, b, tri.gr_dx, tri.gg_dx,
                                        tri.gb_dx, u, v, tri.gu_dx, tri.gv_dx, tex, raw, semi,
                                        semi_mode, dither, (u32)left, (u32)y,
                                        state->mask_set != 0, state->mask_check != 0);
                }
            } else if (!gouraud) {
                write_span_untextured(dst, count, true, tri.verts[0].r, tri.verts[0].g,
                                      tri.verts[0].b, 0, 0, 0, dither, (u32)left, (u32)y,
                                      semi_mode, semi, state->mask_set != 0,
                                      state->mask_check != 0);
            } else {
                s32 r = plane_value(tri.verts[0].r, tri.gr_dx, tri.gr_dy, left, y, tri.verts[0].x,
                                    tri.verts[0].y);
                s32 g = plane_value(tri.verts[0].g, tri.gg_dx, tri.gg_dy, left, y, tri.verts[0].x,
                                    tri.verts[0].y);
                s32 b = plane_value(tri.verts[0].b, tri.gb_dx, tri.gb_dy, left, y, tri.verts[0].x,
                                    tri.verts[0].y);
                write_span_untextured(dst, count, false, r, g, b, tri.gr_dx, tri.gg_dx,
                                      tri.gb_dx, dither, (u32)left, (u32)y, semi_mode, semi,
                                      state->mask_set != 0, state->mask_check != 0);
            }
        }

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
    u32 tpage = state->tpage;
    u32 semi_mode = (tpage >> 5) & 3;
    TextureInfo tex{};
    if (textured) {
        tex = make_texture(vram, tpage, prim->clut, state->tex_window);
        tex.aliased = texture_overlaps_dest(tex, x0, y0, x0 + w, y0 + h);
    }

    for (s32 y = top; y < bottom; y++) {
        u16* dst = vram + (iz)y * RASTER_WIDTH + left;
        s32 count = right - left;
        if (textured) {
            s32 u = (s32)prim->verts[0].u + (flip_x ? -(left - x0) : (left - x0));
            s32 v = (s32)prim->verts[0].v + (flip_y ? -(y - y0) : (y - y0));
            write_span_textured(dst, count, true, prim->verts[0].r, prim->verts[0].g,
                                prim->verts[0].b, 0, 0, 0, u << 8, v << 8,
                                flip_x ? -256 : 256, 0, tex, raw, semi, semi_mode, false,
                                (u32)left, (u32)y, state->mask_set != 0,
                                state->mask_check != 0);
        } else {
            write_span_untextured(dst, count, true, prim->verts[0].r, prim->verts[0].g,
                                  prim->verts[0].b, 0, 0, 0, false, (u32)left, (u32)y,
                                  semi_mode, semi, state->mask_set != 0,
                                  state->mask_check != 0);
        }
    }
}

static s32 abs_s32(s32 value) { return value < 0 ? -value : value; }

void raster_draw_line(u16* vram, RasterState const* state, s32 x0, s32 y0, s32 x1, s32 y1,
                      u32 color0, u32 color1, bool gouraud) {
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

    s32 r0 = (s32)(color0 & 0xFF);
    s32 g0 = (s32)((color0 >> 8) & 0xFF);
    s32 b0 = (s32)((color0 >> 16) & 0xFF);
    s32 r1 = (s32)(color1 & 0xFF);
    s32 g1 = (s32)((color1 >> 8) & 0xFF);
    s32 b1 = (s32)((color1 >> 16) & 0xFF);
    bool dither = (state->tpage & (1u << 9)) != 0;

    s32 step_x = x0 < x1 ? 1 : -1;
    s32 step_y = y0 < y1 ? 1 : -1;
    s32 delta_x = dx;
    s32 delta_y = -dy;
    s32 err = delta_x + delta_y;
    s32 steps = delta_x > -delta_y ? delta_x : -delta_y;

    for (s32 i = 0;; i++) {
        if (x0 >= left && x0 < right && y0 >= top && y0 < bottom) {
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
            if (!(state->mask_check != 0 && (dst[0] & 0x8000) != 0)) {
                u16 color = (u16)(((u32)r >> 3) | (((u32)g >> 3) << 5) |
                                  (((u32)b >> 3) << 10));
                if (state->mask_set != 0) {
                    color |= 0x8000;
                }
                dst[0] = color;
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
