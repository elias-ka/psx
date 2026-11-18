#pragma once

#include "base.h"

// Digital controller switch bits, active low: 0 = pressed.
// ps1_docs/sio/controllersandmemorycards/controllers-standard-digital-analog-controllers.md
enum : u16 {
    PAD_BUTTON_SELECT = 1u << 0,
    PAD_BUTTON_L3 = 1u << 1,
    PAD_BUTTON_R3 = 1u << 2,
    PAD_BUTTON_START = 1u << 3,
    PAD_BUTTON_UP = 1u << 4,
    PAD_BUTTON_RIGHT = 1u << 5,
    PAD_BUTTON_DOWN = 1u << 6,
    PAD_BUTTON_LEFT = 1u << 7,
    PAD_BUTTON_L2 = 1u << 8,
    PAD_BUTTON_R2 = 1u << 9,
    PAD_BUTTON_L1 = 1u << 10,
    PAD_BUTTON_R1 = 1u << 11,
    PAD_BUTTON_TRIANGLE = 1u << 12,
    PAD_BUTTON_CIRCLE = 1u << 13,
    PAD_BUTTON_CROSS = 1u << 14,
    PAD_BUTTON_SQUARE = 1u << 15,
};

inline constexpr u16 PAD_BUTTONS_RELEASED = 0xFFFF;

// Returns the current active-low button halfword. The emulator samples this
// once per controller poll, so the host does not need to latch anything.
using PadInputFn = u16 (*)(void* ctx);
