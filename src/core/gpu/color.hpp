#pragma once

#include "dolphin/BitField.h"

#include "common/types.hpp"

namespace Core::Gpu {

union Rgba {
    u32 bits{0xFF000000};

    BitField<0, 8, u8, u32> r;
    BitField<8, 8, u8, u32> g;
    BitField<16, 8, u8, u32> b;
    BitField<24, 8, u8, u32> a;

    Rgba() = default;

    explicit Rgba(u32 color) : bits(color) {}

    explicit Rgba(u16 color) {
        bits |= static_cast<u32>((color & 0x1F) << 3) << 0;
        bits |= static_cast<u32>(((color >> 5) & 0x1F) << 3) << 8;
        bits |= static_cast<u32>(((color >> 10) & 0x1F) << 3) << 16;
        bits |= 0xFF000000;
    }

    Rgba(u8 r, u8 g, u8 b) {
        bits |= static_cast<u32>(r) << 0;
        bits |= static_cast<u32>(g) << 8;
        bits |= static_cast<u32>(b) << 16;
        bits |= 0xFF000000;
    }
};

union PsxColor {
    u16 bits{};

    BitField<0, 5, u8, u16> r;
    BitField<5, 5, u8, u16> g;
    BitField<10, 5, u8, u16> b;
    BitField<15, 1, bool, u16> mask;

    PsxColor() = default;

    explicit PsxColor(u16 color) : bits(color) {}

    explicit PsxColor(Rgba color) : PsxColor(color.r, color.g, color.b) {}

    PsxColor(u8 r, u8 g, u8 b) {
        bits |= (static_cast<u16>(r) >> 3) << 0;
        bits |= (static_cast<u16>(g) >> 3) << 5;
        bits |= (static_cast<u16>(b) >> 3) << 10;
    }

    explicit operator u16() const { return bits; }

    [[nodiscard]] Rgba ToRgb() const {
        return Rgba{
            static_cast<u8>((r << 3) | (r >> 2)),
            static_cast<u8>((g << 3) | (g >> 2)),
            static_cast<u8>((b << 3) | (b >> 2)),
        };
    }
};

} // namespace Core::Gpu
