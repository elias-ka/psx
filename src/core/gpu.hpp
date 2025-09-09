#pragma once

#include <dolphin/BitField.h>
#include <spdlog/spdlog.h>

#include <array>
#include <optional>
#include <variant>

#include "common/types.hpp"
#include "core/gpu_registers.hpp"

namespace Core::GPU {

enum : u32 {
    VRAM_WIDTH = 1024,
    VRAM_HEIGHT = 512,
    VRAM_SIZE = VRAM_WIDTH * VRAM_HEIGHT,
};

struct Vertex {
    s32 x{};
    s32 y{};
};

struct VRAMCopyFields {
    u16 vram_dest_x{};
    u16 vram_dest_y{};
    u16 copy_width{};
    u16 copy_height{};
    u16 current_row{};
    u16 current_col{};
    u32 halfwords_remaining{};
};

enum class RenderCommand {
    QuickFill,
    RenderPolygon,
    RenderLine,
    RenderRectangle,
    VRAMToVRAMBlit,
    CPUToVRAMBlit,
    VRAMToCPUBlit
};

namespace GP0State {
struct WaitingForCommand {};
struct ReceivingArguments {
    RenderCommand cmd{};
    size_t arg_idx{};
    u32 args_remaining{};
};
struct ReceivingData {
    VRAMCopyFields copy_fields{};
};
struct SendingData {
    VRAMCopyFields copy_fields{};
};
using Variant = std::variant<WaitingForCommand, ReceivingArguments, ReceivingData, SendingData>;
} // namespace GP0State

enum class RectangleSize {
    Variable = 0,
    SinglePixel = 1,
    Sprite8x8 = 2,
    Sprite16x16 = 3,
};

class GPU {
public:
    [[nodiscard]] std::pair<size_t, size_t> GetDisplayResolution() const noexcept {
        const auto width = [&] -> size_t {
            if (m_stat.horizontal_resolution_2 != 0) {
                return 368;
            }
            return m_stat.GetHorizontalRes();
        }();
        const size_t height = m_stat.vertical_resolution == VerticalResolution::Single ? 240 : 480;
        return {width, height};
    }

    [[nodiscard]] std::pair<size_t, size_t> GetDisplayStart() const noexcept {
        return {m_display_vram_start_x, m_display_vram_start_y};
    }

    [[nodiscard]] u32 ReadGP0() noexcept;
    [[nodiscard]] u32 ReadGP1() noexcept;

    void WriteGP0(u32 word) noexcept;
    void WriteGP1(u32 word) noexcept;

    const std::array<u16, VRAM_SIZE>& GetVRAM() const noexcept {
        static constexpr std::array<u16, VRAM_SIZE> EMPTY_VRAM{};
        if (m_stat.display_disable) {
            return EMPTY_VRAM;
        }
        return m_vram;
    }

private:
    GP0State::Variant HandleGP0Command(u32 word);
    GP0State::Variant HandleRenderCommand(RenderCommand cmd);

    VRAMCopyFields InitializeDMA() const;
    void ProcessVRAMToVRAMDMA();
    GP0State::Variant ProcessCPUToVRAMCopy(u32 word, VRAMCopyFields& fields);
    u32 ProcessVRAMToCPUDMA(VRAMCopyFields& fields);

    void QuickFill();
    void RenderRectangle();

    std::array<u16, VRAM_SIZE> m_vram{};
    std::array<u32, 16> m_gp0_args{};
    GP0State::Variant m_gp0_state{GP0State::WaitingForCommand{}};

    u32 m_gpuread{};
    std::optional<u32> m_gpuread_latch;

    GPUSTAT m_stat{.bits = 0x14802000};
    u8 m_texture_window_mask_x{};
    u8 m_texture_window_mask_y{};
    u8 m_texture_window_offset_x{};
    u8 m_texture_window_offset_y{};
    u16 m_drawing_area_top{};
    u16 m_drawing_area_left{};
    u16 m_drawing_area_bottom{};
    u16 m_drawing_area_right{};
    s16 m_drawing_offset_x{};
    s16 m_drawing_offset_y{};
    u16 m_display_vram_start_x{};
    u16 m_display_vram_start_y{};
    u16 m_display_x1{};
    u16 m_display_x2{};
    u16 m_display_y1{};
    u16 m_display_y2{};
};

} // namespace Core::GPU
