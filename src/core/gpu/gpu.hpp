#pragma once

#include <dolphin/BitField.h>
#include <spdlog/spdlog.h>

#include <array>
#include <cassert>
#include <optional>
#include <variant>

#include "common/types.hpp"
#include "core/gpu/color.hpp"
#include "core/gpu/command_fifo.hpp"
#include "core/gpu/registers.hpp"

namespace Core::Gpu {

enum : u32 {
    VRAM_WIDTH = 1024,
    VRAM_HEIGHT = 512,
    VRAM_SIZE = VRAM_WIDTH * VRAM_HEIGHT,
};

template <typename T>
struct Vec2 {
    T x{};
    T y{};

    constexpr bool operator<=>(const Vec2<T>& other) const = default;

    constexpr Vec2<T> operator+(const Vec2<T>& other) const { return {x + other.x, y + other.y}; }
    constexpr Vec2<T> operator-(const Vec2<T>& other) const { return {x - other.x, y - other.y}; }
    constexpr Vec2<T> operator*(T scalar) const { return {x * scalar, y * scalar}; }
    constexpr Vec2<T> operator/(T scalar) const { return {x / scalar, y / scalar}; }
};

struct VramCopyFields {
    Vec2<u16> vram_dest{};
    Vec2<u16> copy_size{};
    Vec2<u16> curr_pos{};
    u32 rem_halfwords{};
};

enum class RenderCommand {
    QuickFill,
    RenderPolygon,
    RenderLine,
    RenderRectangle,
    VRAMToVRAMCopy,
    CPUToVRAMCopy,
    VRAMToCPUCopy
};

namespace Gp0State {
struct WaitingForCommand {};
struct ReceivingArguments {
    RenderCommand cmd{};
    u32 args_remaining{};
};
struct ReceivingData {
    VramCopyFields copy_fields{};
};
struct SendingData {
    VramCopyFields copy_fields{};
};
using Variant = std::variant<WaitingForCommand, ReceivingArguments, ReceivingData, SendingData>;
} // namespace Gp0State

enum class RectangleSize { Variable = 0, SinglePixel = 1, Sprite8x8 = 2, Sprite16x16 = 3 };
enum class TextureMode { Blended = 0, Raw = 1 };
enum class NumVertices { Triple = 0, Quad = 1 };
enum class NumLines { Single = 0, Poly = 1 };
enum class Shading { Flat = 0, Gouraud = 1 };
enum class Primitive { Polygon = 1, Line = 2, Rectangle = 3 };

union RenderCommandBits {
    u32 bits{};

    BitField<0, 24, Rgba, u32> first_vertex_color;  // Not for Raw-Texture
    BitField<24, 1, TextureMode, u32> texture_mode; // Textured-Poly/Rect only
    BitField<25, 1, bool, u32> is_semi_transparent; // All Render Types
    BitField<26, 1, bool, u32> is_textured;         // Poly/Rect only
    BitField<27, 2, RectangleSize, u32> rect_size;  // Rect only
    BitField<27, 1, NumVertices, u32> num_vertices; // Poly only
    BitField<27, 1, NumLines, u32> num_lines;       // Line only
    BitField<28, 1, Shading, u32> shading;          // Poly/Line only
    BitField<29, 3, Primitive, u32> primitive;
};

class Gpu {
public:
    Gpu() = default;

    [[nodiscard]] u32 ReadGp0() noexcept;
    [[nodiscard]] u32 ReadGp1() const noexcept;

    void WriteGp0(u32 word) noexcept;
    void WriteGp1(u32 word) noexcept;

    [[nodiscard]] const std::array<u16, VRAM_SIZE>& Vram() const noexcept {
        static constexpr std::array<u16, VRAM_SIZE> EMPTY_VRAM{};
        if (m_stat.display_disable) {
            return EMPTY_VRAM;
        }
        return m_vram;
    }

private:
    [[nodiscard]] u16 GetPixel(u32 x, u32 y) const;
    void SetPixel(u32 x, u32 y, u16 color);

    [[nodiscard]] u16 GetTexel(Vec2<u32> texcoord, Vec2<u32> clut, TextureColorDepth depth) const;

    Gp0State::Variant HandleGp0Command();
    Gp0State::Variant HandleRenderCommand(RenderCommand cmd);

    VramCopyFields InitializeDma();
    void ProcessVramToVramCopy();
    Gp0State::Variant ProcessCpuToVramCopy(u32 word, VramCopyFields& fields);
    u32 ProcessVramToCpuCopy(VramCopyFields& fields);

    void QuickFill(const RenderCommandBits& cmd);
    void RenderRectangle(const RenderCommandBits& cmd);
    void RasterizePixel(u32 x, u32 y, Rgba color, Vec2<u32> clut, Vec2<u32> texcoord,
                        bool is_textured, bool is_raw_texture, bool is_transparent);

    void SetDrawMode(u32 word);
    void SetTextureWindow(u32 word);
    void SetDrawingAreaStart(u32 word);
    void SetDrawingAreaEnd(u32 word);
    void SetDrawingOffset(u32 word);
    void SetMaskBit(u32 word);

    void SoftReset();
    void ResetCommandBuffer();
    void AcknowledgeInterrupt();
    void SetDisplayEnable(u32 word);
    void SetDmaDirection(u32 word);
    void SetDisplayVramStart(u32 word);
    void SetDisplayRangeHorizontal(u32 word);
    void SetDisplayRangeVertical(u32 word);
    void SetDisplayMode(u32 word);

    void ReadInternalRegister(u8 reg_index);

    std::array<u16, VRAM_SIZE> m_vram{};
    CommandFifo m_command_fifo;
    Gp0State::Variant m_gp0_state{Gp0State::WaitingForCommand{}};

    u32 m_gpuread{};
    std::optional<u32> m_gpuread_latch;

    GpuStat m_stat{.bits = 0x14802000};
    Vec2<u32> m_tex_window_mask{};
    Vec2<u32> m_tex_window_offs{};
    Vec2<u32> m_draw_area_start{};
    Vec2<u32> m_draw_area_end{};
    Vec2<s32> m_draw_offs{};
    Vec2<u32> m_disp_vram_start{};
    Vec2<u32> m_disp_start{};
    Vec2<u32> m_disp_end{};
};

} // namespace Core::Gpu
