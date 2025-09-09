#pragma once

#include <dolphin/BitField.h>

#include "common/types.hpp"

namespace Core::GPU {

enum class SemiTransparency : u8 {
    HalfBackPlusHalfFront = 0, ///< B/2+F/2
    BackPlusFront = 1,         ///< B+F
    BackMinusFront = 2,        ///< B-F
    BackPlusQuarterFront = 3,  ///< B+F/4
};

enum class TextureColorDepth : u8 {
    Bits4 = 0,
    Bits8 = 1,
    Bits15 = 2,
    Reserved = 3,
};

union TexturePage {
    u32 bits{};

    BitField<0, 4, u32> x_base;
    BitField<4, 1, u32> y_base1;
    BitField<5, 2, SemiTransparency, u32> semi_transparency;
    BitField<7, 2, TextureColorDepth, u32> color_depth;
    BitField<9, 1, bool, u32> dither_enable;
    BitField<10, 1, bool, u32> can_draw_to_display_area;
    BitField<11, 1, u32> y_base2;
    BitField<12, 1, bool, u32> x_flip;
    BitField<13, 1, bool, u32> y_flip;

    [[nodiscard]] u32 GetXBase() const noexcept {
        return x_base * 64;
    }

    [[nodiscard]] u32 GetYBase() const noexcept {
        return (y_base1 * 256) + (y_base2 * 512);
    }
};

union TextureWindow {
    u32 bits{};

    BitField<0, 5, u32> mask_x;
    BitField<5, 5, u32> mask_y;
    BitField<10, 5, u32> offset_x;
    BitField<15, 5, u32> offset_y;
};

union MaskBit {
    u32 bits{};

    BitField<0, 1, bool, u32> set_mask_while_drawing;
    BitField<1, 1, bool, u32> check_mask_before_drawing;
};

enum class DMADirection : u8 {
    Off = 0,
    FIFO = 1,
    CPUToGP0 = 2,
    CPUREADToCPU = 3,
};

enum class VideoMode : u8 {
    NTSC = 0,
    PAL = 1,
};

enum class DisplayAreaColorDepth : u8 {
    Bits15 = 0,
    Bits24 = 1,
};

enum class VerticalResolution : u8 {
    Single = 0,
    Double = 1,
};

union GPUSTAT {
    u32 bits{};

    BitField<0, 4, u8, u32> texture_page_x_base;
    BitField<4, 1, u8, u32> texture_page_y_base;
    BitField<5, 2, SemiTransparency, u32> semi_transparency;
    BitField<7, 2, TextureColorDepth, u32> texture_color_depth;
    BitField<9, 1, bool, u32> dither_enable;
    BitField<10, 1, bool, u32> can_draw_to_display_area;
    BitField<11, 1, bool, u32> set_mask_while_drawing;
    BitField<12, 1, bool, u32> check_mask_before_drawing;
    BitField<13, 1, bool, u32> interlace_field;
    BitField<14, 1, bool, u32> flip_screen_horizontally;
    BitField<15, 1, bool, u32> texture_disable;
    BitField<16, 1, u8, u32> horizontal_resolution_2;
    BitField<17, 2, u8, u32> horizontal_resolution_1;
    BitField<19, 1, VerticalResolution, u32> vertical_resolution;
    BitField<20, 1, VideoMode, u32> video_mode;
    BitField<21, 1, DisplayAreaColorDepth, u32> display_area_color_depth;
    BitField<22, 1, bool, u32> vertical_interlace;
    BitField<23, 1, bool, u32> display_disable;
    BitField<24, 1, bool, u32> interrupt_request;
    BitField<25, 1, bool, u32> dma_data_request;
    BitField<26, 1, bool, u32> ready_to_receive_cmd;
    BitField<27, 1, bool, u32> ready_to_send_vram;
    BitField<28, 1, bool, u32> ready_to_receive_dma;
    BitField<29, 2, DMADirection, u32> dma_direction;
    BitField<31, 1, bool, u32> drawing_odd_lines_in_interlace_mode;

    [[nodiscard]] u32 GetHorizontalRes() const {
        return static_cast<u32>((horizontal_resolution_2 & 1) |
                                ((horizontal_resolution_1 & 3) << 1));
    }
};

} // namespace Core::GPU
