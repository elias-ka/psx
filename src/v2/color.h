#pragma once

#include "base.h"

// 15-bit PS1 color helpers. Each channel is 5 bits; expansion replicates the
// top bits so full white maps to 255.
static inline u32 expand5(u32 value) { return (value << 3) | (value >> 2); }

// Packs 0x00BBGGRR into a 15-bit VRAM color.
static inline u16 color_15(u32 rgb) {
    return (u16)(((rgb & 0xFF) >> 3) | (((rgb >> 8) & 0xFF) >> 3) << 5 |
                 (((rgb >> 16) & 0xFF) >> 3) << 10);
}
