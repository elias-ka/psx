#pragma once

#include "common/types.hpp"

#include <dolphin/BitField.h>
#include <spdlog/spdlog.h>

#include <array>
#include <optional>
#include <variant>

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
    BitField<19, 1, bool, u32> vertical_resolution;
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

namespace Command {
struct RenderPolygon {
    u32 color{};
    bool is_raw_texture{};
    bool is_semi_transparent{};
    bool is_textured{};
    bool is_4_vertices{};
    bool is_gouraud_shaded{};
};

struct RenderLine {
    u32 color{};
    bool is_semi_transparent{};
    bool is_polyline{};
    bool is_gouraud_shaded{};
};

struct RenderRectangle {
    u32 color{};
    bool is_raw_texture{};
    bool is_semi_transparent{};
    bool is_textured{};
    u32 rect_size{};
};

struct VRAMToVRAMDMA {};
struct CPUToVRAMDMA {};
struct VRAMToCPUDMA {};

using Variant = std::variant<RenderPolygon, RenderLine, RenderRectangle, VRAMToVRAMDMA,
                             CPUToVRAMDMA, VRAMToCPUDMA>;
} // namespace Command

struct VRAMCopyFields {
    u16 vram_x{};
    u16 vram_y{};
    u16 width{};
    u16 height{};
    u16 curr_x{};
    u16 curr_y{};
    int halfwords_remaining{};
};

namespace GP0State {
struct WaitingForCmd {};

struct WaitingForArgs {
    Command::Variant cmd;
    size_t arg_index{};
    int args_left{};
};

struct ReceivingData {
    VRAMCopyFields fields{};
};

struct SendingData {
    VRAMCopyFields fields{};
};

using Variant = std::variant<WaitingForCmd, WaitingForArgs, ReceivingData, SendingData>;
}; // namespace GP0State

class GPU {
public:
    GPU() : m_vram(1024ULL * 512, 0) {}

    void WriteRegister(u32 offset, u32 value) noexcept;
    u32 ReadRegister(u32 offset) noexcept;

    const std::vector<u16>& GetVRAM() const noexcept {
        return m_vram;
    }

    std::pair<size_t, size_t> GetDisplayStart() const {
        return {m_display_range_x1, m_display_range_y1};
    }

    std::pair<size_t, size_t> GetDisplayResolution() const {
        const auto width =
            (m_gpustat.horizontal_resolution_2 != 0U) ? 368 : m_gpustat.GetHorizontalRes();
        const auto height = m_gpustat.vertical_resolution.Value() ? 240 : 480;
        return {width, height};
    }

private:
    [[nodiscard]] u32 ReadGPUSTAT() const noexcept;
    void WriteGP0(u32 word) noexcept;
    void WriteGP1(u32 word) noexcept;

    void StartWaitingForArgs(u32 cmd_word, Command::Variant cmd, int args_after_cmd) noexcept;

    [[nodiscard]] VRAMCopyFields InitializeDMA() const noexcept;
    [[nodiscard]] GP0State::Variant ExecuteCommand(Command::Variant cmd) noexcept;
    [[nodiscard]] GP0State::Variant ProcessCPUToVRAMDMA(u32 value, VRAMCopyFields& fields) noexcept;
    [[nodiscard]] u32 ProcessVRAMToCPUDMA(VRAMCopyFields& fields) noexcept;

    std::vector<u16> m_vram;

    GP0State::Variant m_gp0;
    std::array<u32, 16> m_gp0_args{};

    u32 m_gpuread{};
    std::optional<u32> m_gpuread_latch;

    GPUSTAT m_gpustat{.bits = 0x14802000};
    TexturePage m_texture_page;
    TextureWindow m_texture_window;
    u16 m_drawing_area_x1{};
    u16 m_drawing_area_y1{};
    u16 m_drawing_area_x2{};
    u16 m_drawing_area_y2{};
    s16 m_drawing_area_x_offset{};
    s16 m_drawing_area_y_offset{};
    MaskBit m_mask_bit;
    u16 m_display_vram_start_x{};
    u16 m_display_vram_start_y{};
    u16 m_display_range_x1{0x200};
    u16 m_display_range_x2{0x200 + (256 * 10)};
    u16 m_display_range_y1{0x10};
    u16 m_display_range_y2{0x10 + 240};
};

} // namespace Core::GPU
