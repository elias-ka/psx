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

enum class RectangleSize { Variable = 0, SinglePixel = 1, Sprite8x8 = 2, Sprite16x16 = 3 };
enum class TextureMode { Blended = 0, Raw = 1 };
enum class NumVertices { Triple = 0, Quad = 1 };
enum class NumLines { Single = 0, Poly = 1 };
enum class Shading { Flat = 0, Gouraud = 1 };
enum class Primitive { Polygon = 1, Line = 2, Rectangle = 3 };

union RenderCommandBits {
    u32 bits{};

    BitField<0, 24, u32> first_vertex_color;        ///< Not for Raw-Texture
    BitField<24, 1, TextureMode, u32> texture_mode; ///< Textured-Polygon/Rectangle only
    BitField<25, 1, bool, u32> is_semi_transparent; ///< All Render Types
    BitField<26, 1, bool, u32> is_textured;         ///< Polygon/Rectangle only
    BitField<27, 2, RectangleSize, u32> rect_size;  ///< Rectangle only
    BitField<27, 1, NumVertices, u32> num_vertices; ///< Polygon only
    BitField<27, 1, NumLines, u32> num_lines;       ///< Line only
    BitField<28, 1, Shading, u32> shading;          ///< Polygon/Line only
    BitField<29, 3, Primitive, u32> primitive;
};

struct Color {
    u8 r;
    u8 g;
    u8 b;

    [[nodiscard]] static u8 Convert5BitTo8Bit(u16 color) {
        return (color << 3) | ((color >> 2) & 0b111);
    }
};

class GPU {
public:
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
    u16 GetPixel(u32 x, u32 y) const;
    void SetPixel(u32 x, u32 y, u16 color);

    enum class IsTransparent { No, Yes };

    template <IsTransparent is_transparent>
    void RasterizePixel(u32 x, u32 y, u16 color);

    GP0State::Variant HandleGP0Command(u32 word);
    GP0State::Variant HandleRenderCommand(RenderCommand cmd);

    VRAMCopyFields InitializeDMA() const;
    void ProcessVRAMToVRAMDMA();
    GP0State::Variant ProcessCPUToVRAMCopy(u32 word, VRAMCopyFields& fields);
    u32 ProcessVRAMToCPUDMA(VRAMCopyFields& fields);

    void QuickFill(const RenderCommandBits& cmd);

    template <GPU::IsTransparent transparent>
    void RenderRectangle(const RenderCommandBits& cmd);

    std::array<u16, VRAM_SIZE> m_vram{};
    std::array<u32, 16> m_gp0_cmd{};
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
