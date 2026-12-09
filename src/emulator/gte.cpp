#include "gte.h"

#include <bit>

// Geometry Transformation Engine (COP2). Register packing, command encodings,
// saturation flags, and the UNR division table follow
// ps1_docs/cpu/gte/geometrytransformationenginegte.md.

// Unsigned Newton-Raphson reciprocal table. The 257th entry covers
// (d - 7FC0h) / 80h = 100h. ps1_docs/cpu/gte/geometrytransformationenginegte.md
static u8 const UNR_TABLE[0x101] = {
    0xFF, 0xFD, 0xFB, 0xF9, 0xF7, 0xF5, 0xF3, 0xF1, 0xEF, 0xEE, 0xEC, 0xEA, 0xE8, 0xE6, 0xE4, 0xE3,
    0xE1, 0xDF, 0xDD, 0xDC, 0xDA, 0xD8, 0xD6, 0xD5, 0xD3, 0xD1, 0xD0, 0xCE, 0xCD, 0xCB, 0xC9, 0xC8,
    0xC6, 0xC5, 0xC3, 0xC1, 0xC0, 0xBE, 0xBD, 0xBB, 0xBA, 0xB8, 0xB7, 0xB5, 0xB4, 0xB2, 0xB1, 0xB0,
    0xAE, 0xAD, 0xAB, 0xAA, 0xA9, 0xA7, 0xA6, 0xA4, 0xA3, 0xA2, 0xA0, 0x9F, 0x9E, 0x9C, 0x9B, 0x9A,
    0x99, 0x97, 0x96, 0x95, 0x94, 0x92, 0x91, 0x90, 0x8F, 0x8D, 0x8C, 0x8B, 0x8A, 0x89, 0x87, 0x86,
    0x85, 0x84, 0x83, 0x82, 0x81, 0x7F, 0x7E, 0x7D, 0x7C, 0x7B, 0x7A, 0x79, 0x78, 0x77, 0x75, 0x74,
    0x73, 0x72, 0x71, 0x70, 0x6F, 0x6E, 0x6D, 0x6C, 0x6B, 0x6A, 0x69, 0x68, 0x67, 0x66, 0x65, 0x64,
    0x63, 0x62, 0x61, 0x60, 0x5F, 0x5E, 0x5D, 0x5D, 0x5C, 0x5B, 0x5A, 0x59, 0x58, 0x57, 0x56, 0x55,
    0x54, 0x53, 0x53, 0x52, 0x51, 0x50, 0x4F, 0x4E, 0x4D, 0x4D, 0x4C, 0x4B, 0x4A, 0x49, 0x48, 0x48,
    0x47, 0x46, 0x45, 0x44, 0x43, 0x43, 0x42, 0x41, 0x40, 0x3F, 0x3F, 0x3E, 0x3D, 0x3C, 0x3C, 0x3B,
    0x3A, 0x39, 0x39, 0x38, 0x37, 0x36, 0x36, 0x35, 0x34, 0x33, 0x33, 0x32, 0x31, 0x31, 0x30, 0x2F,
    0x2E, 0x2E, 0x2D, 0x2C, 0x2C, 0x2B, 0x2A, 0x2A, 0x29, 0x28, 0x28, 0x27, 0x26, 0x26, 0x25, 0x24,
    0x24, 0x23, 0x22, 0x22, 0x21, 0x20, 0x20, 0x1F, 0x1E, 0x1E, 0x1D, 0x1D, 0x1C, 0x1B, 0x1B, 0x1A,
    0x19, 0x19, 0x18, 0x18, 0x17, 0x16, 0x16, 0x15, 0x15, 0x14, 0x14, 0x13, 0x12, 0x12, 0x11, 0x11,
    0x10, 0x0F, 0x0F, 0x0E, 0x0E, 0x0D, 0x0D, 0x0C, 0x0C, 0x0B, 0x0A, 0x0A, 0x09, 0x09, 0x08, 0x08,
    0x07, 0x07, 0x06, 0x06, 0x05, 0x05, 0x04, 0x04, 0x03, 0x03, 0x02, 0x02, 0x01, 0x01, 0x00, 0x00,
    0x00,
};

struct GteVec3 {
    s64 x;
    s64 y;
    s64 z;
};

static inline s64 sign_extend_44(s64 value) {
    u64 bits = (u64)value & 0xFFFFFFFFFFFull;
    if (bits & 0x80000000000ull) {
        return (s64)(bits | 0xFFFFF00000000000ull);
    }
    return (s64)bits;
}

// Matrix elements are packed into 32-bit registers as documented:
// RT11RT12, RT13RT21, RT22RT23, RT31RT32, RT33.
static inline s16 matrix_element(s16 const (*matrix)[2], u32 index) {
    return matrix[index >> 1][index & 1];
}

static inline u32 count_leading_zeroes_32(u32 value) {
    return value == 0 ? 32u : (u32)std::countl_zero(value);
}

// Left shift that normalizes a nonzero 16-bit divisor so bit 15 is set.
static inline u32 normalization_shift_16(u32 value) {
    if (value == 0) {
        return 0;
    }
    return 16u - (u32)std::bit_width((u16)value);
}

// Checks the 44-bit MAC range and records the overflow flag. Returns the value
// truncated to the accumulator width.
static inline s64 check_mac(Gte* gte, u32 index, s64 value) {
    if (value < -0x80000000000ll) {
        gte->flag |= 0x8000000u >> (index - 1);
    } else if (value > 0x7FFFFFFFFFFll) {
        gte->flag |= 0x40000000u >> (index - 1);
    }
    return sign_extend_44(value);
}

static inline s64 clamp_mac0(Gte* gte, s64 value) {
    gte->s_mac0 = value;
    if (value < -0x80000000ll) {
        gte->flag_mac0_underflow = 1;
    } else if (value > 0x7FFFFFFFll) {
        gte->flag_mac0_overflow = 1;
    }
    return value;
}

static inline s32 clamp_mac(Gte* gte, u32 index, s64 value) {
    if (index == 3) {
        gte->s_mac3 = value;
    }
    value = check_mac(gte, index, value);
    return (s32)(value >> gte->sf);
}

static inline s32 clamp_ir(Gte* gte, u32 index, s64 value, s32 lm) {
    u32 bit = 0x1000000u >> (index - 1);
    if (lm && value < 0) {
        gte->flag |= bit;
        return 0;
    }
    if (!lm && value < -0x8000) {
        gte->flag |= bit;
        return -0x8000;
    }
    if (value > 0x7FFF) {
        gte->flag |= bit;
        return 0x7FFF;
    }
    return (s32)value;
}

// IR3 uses MAC3 SAR 12 for the saturation test regardless of sf, while the
// stored value follows sf and lm.
static inline s32 clamp_ir3(Gte* gte, s64 value) {
    s32 value_sf = (s32)(value >> gte->sf);
    s32 value_12 = (s32)(value >> 12);
    s32 minimum = gte->lm ? 0 : -0x8000;

    if (value_12 < -0x8000 || value_12 > 0x7FFF) {
        gte->flag_ir3_overflow = 1;
    }
    if (value_sf < minimum) {
        return minimum;
    }
    if (value_sf > 0x7FFF) {
        return 0x7FFF;
    }
    return value_sf;
}

static inline s32 clamp_ir0(Gte* gte, s32 value) {
    if (value < 0) {
        gte->flag_ir0_overflow = 1;
        return 0;
    }
    if (value > 0x1000) {
        gte->flag_ir0_overflow = 1;
        return 0x1000;
    }
    return value;
}

static inline s32 clamp_sxy(Gte* gte, u32 index, s64 value) {
    if (value < -0x400) {
        gte->flag |= 0x4000u >> (index - 1);
        return -0x400;
    }
    if (value > 0x3FF) {
        gte->flag |= 0x4000u >> (index - 1);
        return 0x3FF;
    }
    return (s32)value;
}

static inline s32 clamp_sz3(Gte* gte, s32 value) {
    if (value < 0) {
        gte->flag_sz3_overflow = 1;
        return 0;
    }
    if (value > 0xFFFF) {
        gte->flag_sz3_overflow = 1;
        return 0xFFFF;
    }
    return value;
}

static inline u8 clamp_rgb(Gte* gte, u32 index, s32 value) {
    if (value < 0) {
        gte->flag |= 0x200000u >> (index - 1);
        return 0;
    }
    if (value > 0xFF) {
        gte->flag |= 0x200000u >> (index - 1);
        return 0xFF;
    }
    return (u8)value;
}

// Unsigned Newton-Raphson division used by RTPS/RTPT. The result is saturated
// to 1FFFFh on overflow or division by zero.
static u32 gte_divide(Gte* gte, u32 h, u32 sz3) {
    if (sz3 == 0 || h >= sz3 * 2) {
        gte->flag_error = 1;
        gte->flag_divide_overflow = 1;
        return 0x1FFFF;
    }

    u32 shift = normalization_shift_16(sz3);
    u32 n = h << shift;
    u32 d = sz3 << shift;
    u32 u = (u32)UNR_TABLE[(d - 0x7FC0u) >> 7] + 0x101;
    u32 d1 = (0x2000080u - d * u) >> 8;
    u32 d2 = (0x80u + d1 * u) >> 8;
    u64 result = ((u64)n * (u64)d2 + 0x8000u) >> 16;

    if (result > 0x1FFFFu) {
        return 0x1FFFFu;
    }
    return (u32)result;
}

static inline void gte_sxy_shift(Gte* gte) {
    gte->sxy[0][0] = gte->sxy[1][0];
    gte->sxy[0][1] = gte->sxy[1][1];
    gte->sxy[1][0] = gte->sxy[2][0];
    gte->sxy[1][1] = gte->sxy[2][1];
}

static inline u32 sxy_read(Gte const* gte, u32 index) {
    return (u32)(u16)gte->sxy[index][0] | ((u32)(u16)gte->sxy[index][1] << 16);
}

static inline void sxy_write(Gte* gte, u32 index, u32 value) {
    gte->sxy[index][0] = (s16)(value & 0xFFFFu);
    gte->sxy[index][1] = (s16)(value >> 16);
}

static inline u32 irgb_value(Gte* gte) {
    s32 r = gte->ir[1] >> 7;
    s32 g = gte->ir[2] >> 7;
    s32 b = gte->ir[3] >> 7;
    if (r < 0) {
        r = 0;
    } else if (r > 0x1F) {
        r = 0x1F;
    }
    if (g < 0) {
        g = 0;
    } else if (g > 0x1F) {
        g = 0x1F;
    }
    if (b < 0) {
        b = 0;
    } else if (b > 0x1F) {
        b = 0x1F;
    }
    gte->irgb = (u16)((u32)r | ((u32)g << 5) | ((u32)b << 10));
    return gte->irgb;
}

// Writes the top of the color FIFO from MAC1..MAC3 and shifts the older
// entries down. MAC values are already shifted by sf.
static void gte_write_color_fifo(Gte* gte) {
    gte->rgb[0].value = gte->rgb[1].value;
    gte->rgb[1].value = gte->rgb[2].value;
    gte->rgb[2].code = (u32)gte->rgbc.code;
    gte->rgb[2].r = clamp_rgb(gte, 1, gte->mac[1] >> 4);
    gte->rgb[2].g = clamp_rgb(gte, 2, gte->mac[2] >> 4);
    gte->rgb[2].b = clamp_rgb(gte, 3, gte->mac[3] >> 4);
}

// [MAC1,MAC2,MAC3] = (LLM * V) SAR (sf*12)
static GteVec3 gte_apply_light(Gte* gte, u32 vector) {
    s64 vx = gte->v[vector].x;
    s64 vy = gte->v[vector].y;
    s64 vz = gte->v[vector].z;

    GteVec3 mac;
    mac.x = (s64)matrix_element(gte->l, 0) * vx + (s64)matrix_element(gte->l, 1) * vy +
            (s64)matrix_element(gte->l, 2) * vz;
    mac.y = (s64)matrix_element(gte->l, 3) * vx + (s64)matrix_element(gte->l, 4) * vy +
            (s64)matrix_element(gte->l, 5) * vz;
    mac.z = (s64)matrix_element(gte->l, 6) * vx + (s64)matrix_element(gte->l, 7) * vy +
            (s64)matrix_element(gte->l, 8) * vz;

    gte->mac[1] = clamp_mac(gte, 1, mac.x);
    gte->mac[2] = clamp_mac(gte, 2, mac.y);
    gte->mac[3] = clamp_mac(gte, 3, mac.z);
    gte->ir[1] = (s16)clamp_ir(gte, 1, gte->mac[1], gte->lm);
    gte->ir[2] = (s16)clamp_ir(gte, 2, gte->mac[2], gte->lm);
    gte->ir[3] = (s16)clamp_ir(gte, 3, gte->mac[3], gte->lm);
    return mac;
}

// [MAC1,MAC2,MAC3] = (BK*1000h + LCM*IR) SAR (sf*12)
static GteVec3 gte_apply_color_matrix(Gte* gte) {
    GteVec3 mac;
    mac.x = (s64)gte->bk[0] << 12;
    mac.x = check_mac(gte, 1, mac.x + (s64)matrix_element(gte->lr, 0) * gte->ir[1]);
    mac.x = check_mac(gte, 1, mac.x + (s64)matrix_element(gte->lr, 1) * gte->ir[2]);
    mac.x = check_mac(gte, 1, mac.x + (s64)matrix_element(gte->lr, 2) * gte->ir[3]);

    mac.y = (s64)gte->bk[1] << 12;
    mac.y = check_mac(gte, 2, mac.y + (s64)matrix_element(gte->lr, 3) * gte->ir[1]);
    mac.y = check_mac(gte, 2, mac.y + (s64)matrix_element(gte->lr, 4) * gte->ir[2]);
    mac.y = check_mac(gte, 2, mac.y + (s64)matrix_element(gte->lr, 5) * gte->ir[3]);

    mac.z = (s64)gte->bk[2] << 12;
    mac.z = check_mac(gte, 3, mac.z + (s64)matrix_element(gte->lr, 6) * gte->ir[1]);
    mac.z = check_mac(gte, 3, mac.z + (s64)matrix_element(gte->lr, 7) * gte->ir[2]);
    mac.z = check_mac(gte, 3, mac.z + (s64)matrix_element(gte->lr, 8) * gte->ir[3]);

    gte->mac[1] = clamp_mac(gte, 1, mac.x);
    gte->mac[2] = clamp_mac(gte, 2, mac.y);
    gte->mac[3] = clamp_mac(gte, 3, mac.z);
    gte->ir[1] = (s16)clamp_ir(gte, 1, gte->mac[1], gte->lm);
    gte->ir[2] = (s16)clamp_ir(gte, 2, gte->mac[2], gte->lm);
    gte->ir[3] = (s16)clamp_ir(gte, 3, gte->mac[3], gte->lm);
    return mac;
}

// [MAC1,MAC2,MAC3] = [R*IR1,G*IR2,B*IR3] SHL 4
static GteVec3 gte_apply_primary(Gte* gte) {
    GteVec3 mac;
    mac.x = ((s64)gte->rgbc.r * gte->ir[1]) << 4;
    mac.y = ((s64)gte->rgbc.g * gte->ir[2]) << 4;
    mac.z = ((s64)gte->rgbc.b * gte->ir[3]) << 4;

    gte->mac[1] = clamp_mac(gte, 1, mac.x);
    gte->mac[2] = clamp_mac(gte, 2, mac.y);
    gte->mac[3] = clamp_mac(gte, 3, mac.z);
    return mac;
}

// [MAC1,MAC2,MAC3] = MAC + (FC - MAC) * IR0, then MAC SAR (sf*12).
// The (FC - MAC) term always saturates as if lm=0.
static void gte_apply_depth_cue(Gte* gte, GteVec3 mac) {
    s32 ir1 = clamp_ir(gte, 1, clamp_mac(gte, 1, ((s64)gte->fc[0] << 12) - mac.x), 0);
    s32 ir2 = clamp_ir(gte, 2, clamp_mac(gte, 2, ((s64)gte->fc[1] << 12) - mac.y), 0);
    s32 ir3 = clamp_ir(gte, 3, clamp_mac(gte, 3, ((s64)gte->fc[2] << 12) - mac.z), 0);

    gte->mac[1] = clamp_mac(gte, 1, mac.x + (s64)gte->ir[0] * ir1);
    gte->mac[2] = clamp_mac(gte, 2, mac.y + (s64)gte->ir[0] * ir2);
    gte->mac[3] = clamp_mac(gte, 3, mac.z + (s64)gte->ir[0] * ir3);
    gte->ir[1] = (s16)clamp_ir(gte, 1, gte->mac[1], gte->lm);
    gte->ir[2] = (s16)clamp_ir(gte, 2, gte->mac[2], gte->lm);
    gte->ir[3] = (s16)clamp_ir(gte, 3, gte->mac[3], gte->lm);
}

static void gte_rtp(Gte* gte, u32 vector, bool depth_cue) {
    s64 vx = gte->v[vector].x;
    s64 vy = gte->v[vector].y;
    s64 vz = gte->v[vector].z;

    s64 m1 = (s64)gte->tr[0] << 12;
    m1 = check_mac(gte, 1, m1 + (s64)matrix_element(gte->rt, 0) * vx);
    m1 = check_mac(gte, 1, m1 + (s64)matrix_element(gte->rt, 1) * vy);
    m1 = check_mac(gte, 1, m1 + (s64)matrix_element(gte->rt, 2) * vz);

    s64 m2 = (s64)gte->tr[1] << 12;
    m2 = check_mac(gte, 2, m2 + (s64)matrix_element(gte->rt, 3) * vx);
    m2 = check_mac(gte, 2, m2 + (s64)matrix_element(gte->rt, 4) * vy);
    m2 = check_mac(gte, 2, m2 + (s64)matrix_element(gte->rt, 5) * vz);

    s64 m3 = (s64)gte->tr[2] << 12;
    m3 = check_mac(gte, 3, m3 + (s64)matrix_element(gte->rt, 6) * vx);
    m3 = check_mac(gte, 3, m3 + (s64)matrix_element(gte->rt, 7) * vy);
    m3 = check_mac(gte, 3, m3 + (s64)matrix_element(gte->rt, 8) * vz);

    gte->mac[1] = clamp_mac(gte, 1, m1);
    gte->mac[2] = clamp_mac(gte, 2, m2);
    gte->mac[3] = clamp_mac(gte, 3, m3);

    gte->ir[1] = (s16)clamp_ir(gte, 1, gte->mac[1], gte->lm);
    gte->ir[2] = (s16)clamp_ir(gte, 2, gte->mac[2], gte->lm);
    gte->ir[3] = (s16)clamp_ir3(gte, gte->s_mac3);

    gte->sz[0] = gte->sz[1];
    gte->sz[1] = gte->sz[2];
    gte->sz[2] = gte->sz[3];
    gte->sz[3] = (u16)clamp_sz3(gte, (s32)(gte->s_mac3 >> 12));

    u32 div = gte_divide(gte, gte->h & 0xFFFFu, gte->sz[3]);
    gte_sxy_shift(gte);
    gte->sxy[2][0] = (s16)clamp_sxy(
        gte, 1, clamp_mac0(gte, (s64)(s32)gte->ofx + (s64)gte->ir[1] * (s64)(s32)div) >> 16);
    gte->sxy[2][1] = (s16)clamp_sxy(
        gte, 2, clamp_mac0(gte, (s64)(s32)gte->ofy + (s64)gte->ir[2] * (s64)(s32)div) >> 16);

    if (depth_cue) {
        s64 mac0 = clamp_mac0(gte, (s64)gte->dqb + (s64)gte->dqa * (s64)(s32)div);
        gte->mac[0] = (s32)mac0;
        gte->ir[0] = (s16)clamp_ir0(gte, (s32)(mac0 >> 12));
    }
}

static void gte_nclip(Gte* gte) {
    s64 value = (s64)gte->sxy[0][0] * ((s64)gte->sxy[1][1] - gte->sxy[2][1]);
    value += (s64)gte->sxy[1][0] * ((s64)gte->sxy[2][1] - gte->sxy[0][1]);
    value += (s64)gte->sxy[2][0] * ((s64)gte->sxy[0][1] - gte->sxy[1][1]);
    gte->mac[0] = (s32)clamp_mac0(gte, value);
}

static void gte_op(Gte* gte) {
    s64 rt11 = matrix_element(gte->rt, 0);
    s64 rt22 = matrix_element(gte->rt, 4);
    s64 rt33 = matrix_element(gte->rt, 8);

    gte->mac[1] = clamp_mac(gte, 1, rt22 * gte->ir[3] - rt33 * gte->ir[2]);
    gte->mac[2] = clamp_mac(gte, 2, rt33 * gte->ir[1] - rt11 * gte->ir[3]);
    gte->mac[3] = clamp_mac(gte, 3, rt11 * gte->ir[2] - rt22 * gte->ir[1]);

    gte->ir[1] = (s16)clamp_ir(gte, 1, gte->mac[1], gte->lm);
    gte->ir[2] = (s16)clamp_ir(gte, 2, gte->mac[2], gte->lm);
    gte->ir[3] = (s16)clamp_ir(gte, 3, gte->mac[3], gte->lm);
}

static void gte_mvmva(Gte* gte) {
    s16 mx[9];
    if (gte->mx == 3) {
        // Hardware quirk: the reserved matrix is built from RGBC/IR0/RT.
        mx[0] = (s16) - ((s32)gte->rgbc.r << 4);
        mx[1] = (s16)((s32)gte->rgbc.r << 4);
        mx[2] = gte->ir[0];
        mx[3] = matrix_element(gte->rt, 2);
        mx[4] = matrix_element(gte->rt, 2);
        mx[5] = matrix_element(gte->rt, 2);
        mx[6] = matrix_element(gte->rt, 4);
        mx[7] = matrix_element(gte->rt, 4);
        mx[8] = matrix_element(gte->rt, 4);
    } else {
        s16 const(*source)[2] = gte->rt;
        if (gte->mx == 1) {
            source = gte->l;
        } else if (gte->mx == 2) {
            source = gte->lr;
        }
        for (u32 i = 0; i < 9; i++) {
            mx[i] = matrix_element(source, i);
        }
    }

    s64 vx;
    s64 vy;
    s64 vz;
    if (gte->v_sel == 3) {
        vx = gte->ir[1];
        vy = gte->ir[2];
        vz = gte->ir[3];
    } else {
        vx = gte->v[gte->v_sel].x;
        vy = gte->v[gte->v_sel].y;
        vz = gte->v[gte->v_sel].z;
    }

    s64 tx = 0;
    s64 ty = 0;
    s64 tz = 0;
    bool far_color = false;
    switch (gte->cv) {
    case 0:
        tx = gte->tr[0];
        ty = gte->tr[1];
        tz = gte->tr[2];
        break;
    case 1:
        tx = gte->bk[0];
        ty = gte->bk[1];
        tz = gte->bk[2];
        break;
    case 2:
        tx = gte->fc[0];
        ty = gte->fc[1];
        tz = gte->fc[2];
        far_color = true;
        break;
    default:
        break;
    }

    s64 m1;
    s64 m2;
    s64 m3;
    if (far_color) {
        // The far-color translation is not added correctly by the hardware,
        // but the overflow flags still reflect the full operation.
        m1 = check_mac(gte, 1, (s64)mx[1] * vy);
        m2 = check_mac(gte, 2, (s64)mx[4] * vy);
        m3 = check_mac(gte, 3, (s64)mx[7] * vy);
        m1 = check_mac(gte, 1, m1 + (s64)mx[2] * vz);
        m2 = check_mac(gte, 2, m2 + (s64)mx[5] * vz);
        m3 = check_mac(gte, 3, m3 + (s64)mx[8] * vz);

        (void)clamp_ir(gte, 1, clamp_mac(gte, 1, (tx << 12) + (s64)mx[0] * vx), 0);
        (void)clamp_ir(gte, 2, clamp_mac(gte, 2, (ty << 12) + (s64)mx[3] * vx), 0);
        (void)clamp_ir(gte, 3, clamp_mac(gte, 3, (tz << 12) + (s64)mx[6] * vx), 0);
    } else {
        m1 = check_mac(gte, 1, (tx << 12) + (s64)mx[0] * vx);
        m1 = check_mac(gte, 1, m1 + (s64)mx[1] * vy);
        m1 = check_mac(gte, 1, m1 + (s64)mx[2] * vz);

        m2 = check_mac(gte, 2, (ty << 12) + (s64)mx[3] * vx);
        m2 = check_mac(gte, 2, m2 + (s64)mx[4] * vy);
        m2 = check_mac(gte, 2, m2 + (s64)mx[5] * vz);

        m3 = check_mac(gte, 3, (tz << 12) + (s64)mx[6] * vx);
        m3 = check_mac(gte, 3, m3 + (s64)mx[7] * vy);
        m3 = check_mac(gte, 3, m3 + (s64)mx[8] * vz);
    }

    gte->mac[1] = clamp_mac(gte, 1, m1);
    gte->mac[2] = clamp_mac(gte, 2, m2);
    gte->mac[3] = clamp_mac(gte, 3, m3);
    gte->ir[1] = (s16)clamp_ir(gte, 1, gte->mac[1], gte->lm);
    gte->ir[2] = (s16)clamp_ir(gte, 2, gte->mac[2], gte->lm);
    gte->ir[3] = (s16)clamp_ir(gte, 3, gte->mac[3], gte->lm);
}

static void gte_ncs(Gte* gte) {
    (void)gte_apply_light(gte, 0);
    (void)gte_apply_color_matrix(gte);
    gte_write_color_fifo(gte);
}

static void gte_nct(Gte* gte) {
    for (u32 vector = 0; vector < 3; vector++) {
        (void)gte_apply_light(gte, vector);
        (void)gte_apply_color_matrix(gte);
        gte_write_color_fifo(gte);
    }
}

static void gte_nccs(Gte* gte) {
    (void)gte_apply_light(gte, 0);
    (void)gte_apply_color_matrix(gte);
    (void)gte_apply_primary(gte);
    gte_write_color_fifo(gte);
    gte->ir[1] = (s16)clamp_ir(gte, 1, gte->mac[1], gte->lm);
    gte->ir[2] = (s16)clamp_ir(gte, 2, gte->mac[2], gte->lm);
    gte->ir[3] = (s16)clamp_ir(gte, 3, gte->mac[3], gte->lm);
}

static void gte_ncct(Gte* gte) {
    for (u32 vector = 0; vector < 3; vector++) {
        (void)gte_apply_light(gte, vector);
        (void)gte_apply_color_matrix(gte);
        (void)gte_apply_primary(gte);
        gte_write_color_fifo(gte);
        gte->ir[1] = (s16)clamp_ir(gte, 1, gte->mac[1], gte->lm);
        gte->ir[2] = (s16)clamp_ir(gte, 2, gte->mac[2], gte->lm);
        gte->ir[3] = (s16)clamp_ir(gte, 3, gte->mac[3], gte->lm);
    }
}

static void gte_ncds(Gte* gte) {
    (void)gte_apply_light(gte, 0);
    (void)gte_apply_color_matrix(gte);
    GteVec3 mac = gte_apply_primary(gte);
    gte_apply_depth_cue(gte, mac);
    gte_write_color_fifo(gte);
}

static void gte_ncdt(Gte* gte) {
    for (u32 vector = 0; vector < 3; vector++) {
        (void)gte_apply_light(gte, vector);
        (void)gte_apply_color_matrix(gte);
        GteVec3 mac = gte_apply_primary(gte);
        gte_apply_depth_cue(gte, mac);
        gte_write_color_fifo(gte);
    }
}

static void gte_cc(Gte* gte) {
    (void)gte_apply_color_matrix(gte);
    (void)gte_apply_primary(gte);
    gte_write_color_fifo(gte);
    gte->ir[1] = (s16)clamp_ir(gte, 1, gte->mac[1], gte->lm);
    gte->ir[2] = (s16)clamp_ir(gte, 2, gte->mac[2], gte->lm);
    gte->ir[3] = (s16)clamp_ir(gte, 3, gte->mac[3], gte->lm);
}

static void gte_cdp(Gte* gte) {
    (void)gte_apply_color_matrix(gte);
    GteVec3 mac = gte_apply_primary(gte);
    gte_apply_depth_cue(gte, mac);
    gte_write_color_fifo(gte);
}

static void gte_dcpl(Gte* gte) {
    GteVec3 mac = gte_apply_primary(gte);
    gte_apply_depth_cue(gte, mac);
    gte_write_color_fifo(gte);
}

static void gte_dpcs(Gte* gte) {
    GteVec3 mac;
    mac.x = (s64)gte->rgbc.r << 16;
    mac.y = (s64)gte->rgbc.g << 16;
    mac.z = (s64)gte->rgbc.b << 16;
    gte_apply_depth_cue(gte, mac);
    gte_write_color_fifo(gte);
}

static void gte_dpct(Gte* gte) {
    for (u32 i = 0; i < 3; i++) {
        // DPCT reads R,G,B from RGB0 (the bottom of the color FIFO) but CODE
        // from RGBC.
        GteVec3 mac;
        mac.x = (s64)gte->rgb[0].r << 16;
        mac.y = (s64)gte->rgb[0].g << 16;
        mac.z = (s64)gte->rgb[0].b << 16;
        gte_apply_depth_cue(gte, mac);
        gte_write_color_fifo(gte);
    }
}

static void gte_intpl(Gte* gte) {
    GteVec3 mac;
    mac.x = (s64)gte->ir[1] << 12;
    mac.y = (s64)gte->ir[2] << 12;
    mac.z = (s64)gte->ir[3] << 12;
    gte_apply_depth_cue(gte, mac);
    gte_write_color_fifo(gte);
}

static void gte_gpf(Gte* gte) {
    gte->mac[1] = clamp_mac(gte, 1, (s64)gte->ir[0] * gte->ir[1]);
    gte->mac[2] = clamp_mac(gte, 2, (s64)gte->ir[0] * gte->ir[2]);
    gte->mac[3] = clamp_mac(gte, 3, (s64)gte->ir[0] * gte->ir[3]);
    gte->ir[1] = (s16)clamp_ir(gte, 1, gte->mac[1], gte->lm);
    gte->ir[2] = (s16)clamp_ir(gte, 2, gte->mac[2], gte->lm);
    gte->ir[3] = (s16)clamp_ir(gte, 3, gte->mac[3], gte->lm);
    gte_write_color_fifo(gte);
}

static void gte_gpl(Gte* gte) {
    gte->mac[1] = clamp_mac(gte, 1, ((s64)gte->mac[1] << gte->sf) + (s64)gte->ir[0] * gte->ir[1]);
    gte->mac[2] = clamp_mac(gte, 2, ((s64)gte->mac[2] << gte->sf) + (s64)gte->ir[0] * gte->ir[2]);
    gte->mac[3] = clamp_mac(gte, 3, ((s64)gte->mac[3] << gte->sf) + (s64)gte->ir[0] * gte->ir[3]);
    gte->ir[1] = (s16)clamp_ir(gte, 1, gte->mac[1], gte->lm);
    gte->ir[2] = (s16)clamp_ir(gte, 2, gte->mac[2], gte->lm);
    gte->ir[3] = (s16)clamp_ir(gte, 3, gte->mac[3], gte->lm);
    gte_write_color_fifo(gte);
}

static void gte_avsz3(Gte* gte) {
    s64 average = (s64)gte->zsf3 * ((s32)gte->sz[1] + gte->sz[2] + gte->sz[3]);
    gte->mac[0] = (s32)clamp_mac0(gte, average);
    gte->otz = (u16)clamp_sz3(gte, (s32)(average >> 12));
}

static void gte_avsz4(Gte* gte) {
    s64 average = (s64)gte->zsf4 * ((s32)gte->sz[0] + gte->sz[1] + gte->sz[2] + gte->sz[3]);
    gte->mac[0] = (s32)clamp_mac0(gte, average);
    gte->otz = (u16)clamp_sz3(gte, (s32)(average >> 12));
}

static void gte_sqr(Gte* gte) {
    gte->mac[1] = clamp_mac(gte, 1, (s64)gte->ir[1] * gte->ir[1]);
    gte->mac[2] = clamp_mac(gte, 2, (s64)gte->ir[2] * gte->ir[2]);
    gte->mac[3] = clamp_mac(gte, 3, (s64)gte->ir[3] * gte->ir[3]);
    gte->ir[1] = (s16)clamp_ir(gte, 1, gte->mac[1], gte->lm);
    gte->ir[2] = (s16)clamp_ir(gte, 2, gte->mac[2], gte->lm);
    gte->ir[3] = (s16)clamp_ir(gte, 3, gte->mac[3], gte->lm);
}

void gte_reset(Gte* gte) { mem_zero(gte, (iz)sizeof(*gte)); }

u32 gte_read_data(Gte* gte, u32 reg) {
    switch (reg) {
    case 0:
        return (u32)(u16)gte->v[0].x | ((u32)(u16)gte->v[0].y << 16);
    case 1:
        return (u32)(s32)gte->v[0].z;
    case 2:
        return (u32)(u16)gte->v[1].x | ((u32)(u16)gte->v[1].y << 16);
    case 3:
        return (u32)(s32)gte->v[1].z;
    case 4:
        return (u32)(u16)gte->v[2].x | ((u32)(u16)gte->v[2].y << 16);
    case 5:
        return (u32)(s32)gte->v[2].z;
    case 6:
        return gte_color_word(gte->rgbc);
    case 7:
        return gte->otz;
    case 8:
    case 9:
    case 10:
    case 11:
        return (u32)(s32)gte->ir[reg - 8];
    case 12:
    case 13:
    case 14:
        return sxy_read(gte, reg - 12);
    case 15:
        // SXYP is a mirror of SXY2; writes to it move the FIFO instead.
        return sxy_read(gte, 2);
    case 16:
    case 17:
    case 18:
    case 19:
        return gte->sz[reg - 16];
    case 20:
    case 21:
    case 22:
        return gte_color_word(gte->rgb[reg - 20]);
    case 23:
        return gte->res1;
    case 24:
    case 25:
    case 26:
    case 27:
        return (u32)gte->mac[reg - 24];
    case 28:
    case 29:
        return irgb_value(gte);
    case 30:
        return (u32)gte->lzcs;
    case 31:
        return (u32)gte->lzcr;
    default:
        return 0;
    }
}

void gte_write_data(Gte* gte, u32 reg, u32 value) {
    switch (reg) {
    case 0:
        gte->v[0].x = (s16)(value & 0xFFFFu);
        gte->v[0].y = (s16)(value >> 16);
        break;
    case 1:
        gte->v[0].z = (s16)value;
        break;
    case 2:
        gte->v[1].x = (s16)(value & 0xFFFFu);
        gte->v[1].y = (s16)(value >> 16);
        break;
    case 3:
        gte->v[1].z = (s16)value;
        break;
    case 4:
        gte->v[2].x = (s16)(value & 0xFFFFu);
        gte->v[2].y = (s16)(value >> 16);
        break;
    case 5:
        gte->v[2].z = (s16)value;
        break;
    case 6:
        gte_color_set_word(&gte->rgbc, value);
        break;
    case 7:
        gte->otz = (u16)value;
        break;
    case 8:
    case 9:
    case 10:
    case 11:
        gte->ir[reg - 8] = (s16)value;
        break;
    case 12:
    case 13:
    case 14:
        sxy_write(gte, reg - 12, value);
        break;
    case 15:
        sxy_write(gte, 3, value);
        gte->sxy[0][0] = gte->sxy[1][0];
        gte->sxy[0][1] = gte->sxy[1][1];
        gte->sxy[1][0] = gte->sxy[2][0];
        gte->sxy[1][1] = gte->sxy[2][1];
        gte->sxy[2][0] = gte->sxy[3][0];
        gte->sxy[2][1] = gte->sxy[3][1];
        break;
    case 16:
    case 17:
    case 18:
    case 19:
        gte->sz[reg - 16] = (u16)value;
        break;
    case 20:
    case 21:
    case 22:
        gte_color_set_word(&gte->rgb[reg - 20], value);
        break;
    case 23:
        gte->res1 = value;
        break;
    case 24:
    case 25:
    case 26:
    case 27:
        // MTC2 lands in the 32-bit register; keep the wider intermediate used
        // by the next command in step with what software wrote.
        gte->mac[reg - 24] = (s32)value;
        if (reg == 24) {
            gte->s_mac0 = gte->mac[0];
        } else if (reg == 27) {
            gte->s_mac3 = gte->mac[3];
        }
        break;
    case 28:
        gte->irgb = (u16)(value & 0x7FFFu);
        gte->ir[1] = (s16)((gte->irgb & 0x1Fu) * 0x80u);
        gte->ir[2] = (s16)(((gte->irgb >> 5) & 0x1Fu) * 0x80u);
        gte->ir[3] = (s16)(((gte->irgb >> 10) & 0x1Fu) * 0x80u);
        break;
    case 29:
        // ORGB is read-only.
        break;
    case 30:
        gte->lzcs = (s32)value;
        if (value == 0 || value == 0xFFFFFFFFu) {
            gte->lzcr = 32;
        } else if ((value & 0x80000000u) != 0) {
            gte->lzcr = (s32)count_leading_zeroes_32(~value);
        } else {
            gte->lzcr = (s32)count_leading_zeroes_32(value);
        }
        break;
    case 31:
        // LZCR is read-only.
        break;
    default:
        break;
    }
}

u32 gte_read_control(Gte* gte, u32 reg) {
    switch (reg) {
    case 32:
    case 33:
    case 34:
    case 35:
        return (u32)(u16)gte->rt[reg - 32][0] | ((u32)(u16)gte->rt[reg - 32][1] << 16);
    case 36:
        return (u32)(s32)gte->rt[4][0];
    case 37:
    case 38:
    case 39:
        return (u32)gte->tr[reg - 37];
    case 40:
    case 41:
    case 42:
    case 43:
        return (u32)(u16)gte->l[reg - 40][0] | ((u32)(u16)gte->l[reg - 40][1] << 16);
    case 44:
        return (u32)(s32)gte->l[4][0];
    case 45:
    case 46:
    case 47:
        return (u32)gte->bk[reg - 45];
    case 48:
    case 49:
    case 50:
    case 51:
        return (u32)(u16)gte->lr[reg - 48][0] | ((u32)(u16)gte->lr[reg - 48][1] << 16);
    case 52:
        return (u32)(s32)gte->lr[4][0];
    case 53:
    case 54:
    case 55:
        return (u32)gte->fc[reg - 53];
    case 56:
        return gte->ofx;
    case 57:
        return gte->ofy;
    case 58:
        // The hardware sign-extends the unsigned 16-bit H value on read.
        return (u32)(s32)(s16)gte->h;
    case 59:
        return (u32)(s32)gte->dqa;
    case 60:
        return (u32)gte->dqb;
    case 61:
        return (u32)(s32)gte->zsf3;
    case 62:
        return (u32)(s32)gte->zsf4;
    case 63: {
        u32 flag = gte->flag & 0x7FFFF000u;
        if ((gte->flag & 0x7F87E000u) != 0) {
            flag |= 0x80000000u;
        }
        return flag;
    }
    default:
        return 0;
    }
}

void gte_write_control(Gte* gte, u32 reg, u32 value) {
    switch (reg) {
    case 32:
    case 33:
    case 34:
    case 35:
        gte->rt[reg - 32][0] = (s16)(value & 0xFFFFu);
        gte->rt[reg - 32][1] = (s16)(value >> 16);
        break;
    case 36:
        gte->rt[4][0] = (s16)value;
        break;
    case 37:
    case 38:
    case 39:
        gte->tr[reg - 37] = (s32)value;
        break;
    case 40:
    case 41:
    case 42:
    case 43:
        gte->l[reg - 40][0] = (s16)(value & 0xFFFFu);
        gte->l[reg - 40][1] = (s16)(value >> 16);
        break;
    case 44:
        gte->l[4][0] = (s16)value;
        break;
    case 45:
    case 46:
    case 47:
        gte->bk[reg - 45] = (s32)value;
        break;
    case 48:
    case 49:
    case 50:
    case 51:
        gte->lr[reg - 48][0] = (s16)(value & 0xFFFFu);
        gte->lr[reg - 48][1] = (s16)(value >> 16);
        break;
    case 52:
        gte->lr[4][0] = (s16)value;
        break;
    case 53:
    case 54:
    case 55:
        gte->fc[reg - 53] = (s32)value;
        break;
    case 56:
        gte->ofx = value;
        break;
    case 57:
        gte->ofy = value;
        break;
    case 58:
        gte->h = (u16)value;
        break;
    case 59:
        gte->dqa = (s16)value;
        break;
    case 60:
        gte->dqb = (s32)value;
        break;
    case 61:
        gte->zsf3 = (s16)value;
        break;
    case 62:
        gte->zsf4 = (s16)value;
        break;
    case 63:
        gte->flag = value & 0x7FFFF000u;
        break;
    default:
        break;
    }
}

// COP2 command-word fields. ps1_docs/cpu/gte/geometrytransformationenginegte.md
union GteCommandBits {
    u32 value;
    BitField<0, 6, u32> opcode;
    BitField<10, 1, u32> lm;
    BitField<13, 2, u32> cv;
    BitField<15, 2, u32> v_sel;
    BitField<17, 2, u32> mx;
    BitField<19, 1, u32> sf;
};

void gte_execute(Gte* gte, u32 command) {
    GteCommandBits cmd;
    cmd.value = command;
    gte->lm = cmd.lm ? 1 : 0;
    gte->sf = cmd.sf ? 12 : 0;
    gte->mx = (s32)(u32)cmd.mx;
    gte->v_sel = (s32)(u32)cmd.v_sel;
    gte->cv = (s32)(u32)cmd.cv;
    gte->flag = 0;

    switch ((u32)cmd.opcode) {
    case 0x01:
        gte_rtp(gte, 0, true);
        break;
    case 0x06:
        gte_nclip(gte);
        break;
    case 0x0C:
        gte_op(gte);
        break;
    case 0x10:
        gte_dpcs(gte);
        break;
    case 0x11:
        gte_intpl(gte);
        break;
    case 0x12:
        gte_mvmva(gte);
        break;
    case 0x13:
        gte_ncds(gte);
        break;
    case 0x14:
        gte_cdp(gte);
        break;
    case 0x16:
        gte_ncdt(gte);
        break;
    case 0x1B:
        gte_nccs(gte);
        break;
    case 0x1C:
        gte_cc(gte);
        break;
    case 0x1E:
        gte_ncs(gte);
        break;
    case 0x20:
        gte_nct(gte);
        break;
    case 0x28:
        gte_sqr(gte);
        break;
    case 0x29:
        gte_dcpl(gte);
        break;
    case 0x2A:
        gte_dpct(gte);
        break;
    case 0x2D:
        gte_avsz3(gte);
        break;
    case 0x2E:
        gte_avsz4(gte);
        break;
    case 0x30:
        gte_rtp(gte, 0, false);
        gte_rtp(gte, 1, false);
        gte_rtp(gte, 2, true);
        break;
    case 0x3D:
        gte_gpf(gte);
        break;
    case 0x3E:
        gte_gpl(gte);
        break;
    case 0x3F:
        gte_ncct(gte);
        break;
    default:
        // Reserved command numbers are ignored.
        break;
    }
}

// ps1_docs/cpu/gte/geometrytransformationenginegte.md, command list.
u32 gte_command_cycles(u32 command) {
    GteCommandBits cmd;
    cmd.value = command;
    switch ((u32)cmd.opcode) {
    case 0x01:
        return 15; // RTPS
    case 0x06:
        return 8; // NCLIP
    case 0x0C:
        return 6; // OP
    case 0x10:
        return 8; // DPCS
    case 0x11:
        return 8; // INTPL
    case 0x12:
        return 8; // MVMVA
    case 0x13:
        return 19; // NCDS
    case 0x14:
        return 13; // CDP
    case 0x16:
        return 44; // NCDT
    case 0x1B:
        return 17; // NCCS
    case 0x1C:
        return 11; // CC
    case 0x1E:
        return 14; // NCS
    case 0x20:
        return 30; // NCT
    case 0x28:
        return 5; // SQR
    case 0x29:
        return 8; // DCPL
    case 0x2A:
        return 17; // DPCT
    case 0x2D:
        return 5; // AVSZ3
    case 0x2E:
        return 6; // AVSZ4
    case 0x30:
        return 23; // RTPT
    case 0x3D:
        return 5; // GPF
    case 0x3E:
        return 5; // GPL
    case 0x3F:
        return 39; // NCCT
    default:
        return 1;
    }
}
