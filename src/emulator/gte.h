#pragma once

#include "base.h"

// Geometry Transformation Engine (COP2). Register layout and command
// semantics: ps1_docs/cpu/gte/geometrytransformationenginegte.md.
struct GteVertex {
    s16 x;
    s16 y;
    s16 z;
};

struct GteColor {
    alignas(u32) u8 c[4]; // R, G, B, CD
};

static_assert(sizeof(GteColor) == 4 && alignof(GteColor) == 4,
              "GteColor must keep the u32 register layout");

constexpr u32 gte_color_word(GteColor color) {
    return (u32)color.c[0] | ((u32)color.c[1] << 8) | ((u32)color.c[2] << 16) |
           ((u32)color.c[3] << 24);
}

inline void gte_color_set_word(GteColor* color, u32 word) {
    color->c[0] = (u8)word;
    color->c[1] = (u8)(word >> 8);
    color->c[2] = (u8)(word >> 16);
    color->c[3] = (u8)(word >> 24);
}

struct Gte {
    // Data registers.
    GteVertex v[3];
    GteColor rgbc;
    u16 otz;
    s16 ir[4];
    s16 sxy[4][2];
    u16 sz[4];
    GteColor rgb[3];
    u32 res1;
    s32 mac[4];
    u16 irgb;
    u16 orgb;
    s32 lzcs;
    s32 lzcr;

    // Control registers. The 3x3 matrices use the GTE register packing:
    // [0][0..1] = row 0 columns 0..1, [1][0..1] = row 0 column 2 / row 1 column 0,
    // and so on; [4][0] is element 33.
    s16 rt[5][2];
    s32 tr[3];
    s16 l[5][2];
    s32 bk[3];
    s16 lr[5][2];
    s32 fc[3];
    u32 ofx;
    u32 ofy;
    u16 h;
    s16 dqa;
    s32 dqb;
    s16 zsf3;
    s16 zsf4;
    u32 flag;

    // Command fields latched from the COP2 command word.
    s32 lm;
    s32 sf;
    s32 mx;
    s32 v_sel;
    s32 cv;

    s64 s_mac0;
    s64 s_mac3;
};

void gte_reset(Gte* gte);
u32 gte_read_data(Gte* gte, u32 reg);
void gte_write_data(Gte* gte, u32 reg, u32 value);
u32 gte_read_control(Gte* gte, u32 reg);
void gte_write_control(Gte* gte, u32 reg, u32 value);
void gte_execute(Gte* gte, u32 command);
u32 gte_command_cycles(u32 command);
