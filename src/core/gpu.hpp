#pragma once

#include <dolphin/BitField.h>
#include <glm/vec2.hpp>
#include <spdlog/spdlog.h>

#include <array>
#include <cassert>
#include <optional>
#include <variant>

#include "common/types.hpp"
#include "core/gpu_registers.hpp"

namespace Core::Gpu {

constexpr size_t COMMAND_FIFO_SIZE = 16;

enum : u32 {
  VRAM_WIDTH = 1024,
  VRAM_HEIGHT = 512,
  VRAM_SIZE = VRAM_WIDTH * VRAM_HEIGHT,
};

struct VramCopyFields {
  glm::u16vec2 vram_dest{};
  glm::u16vec2 copy_size{};
  glm::u16vec2 curr_pos{};
  u32 halfwords_remaining{};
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
using Variant = std::variant<WaitingForCommand, ReceivingArguments,
                             ReceivingData, SendingData>;
} // namespace Gp0State

enum class RectangleSize {
  Variable = 0,
  SinglePixel = 1,
  Sprite8x8 = 2,
  Sprite16x16 = 3
};
enum class TextureMode { Blended = 0, Raw = 1 };
enum class NumVertices { Triple = 0, Quad = 1 };
enum class NumLines { Single = 0, Poly = 1 };
enum class Shading { Flat = 0, Gouraud = 1 };
enum class Primitive { Polygon = 1, Line = 2, Rectangle = 3 };

union RenderCommandBits {
  u32 bits{};

  BitField<0, 24, u32> first_vertex_color;        // Not for Raw-Texture
  BitField<24, 1, TextureMode, u32> texture_mode; // Textured-Poly/Rect only
  BitField<25, 1, bool, u32> is_semi_transparent; // All Render Types
  BitField<26, 1, bool, u32> is_textured;         // Poly/Rect only
  BitField<27, 2, RectangleSize, u32> rect_size;  // Rect only
  BitField<27, 1, NumVertices, u32> num_vertices; // Poly only
  BitField<27, 1, NumLines, u32> num_lines;       // Line only
  BitField<28, 1, Shading, u32> shading;          // Poly/Line only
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

class CommandFifo {
public:
  CommandFifo() = default;

  [[nodiscard]] bool IsEmpty() const noexcept {
    return m_read_index == m_write_index;
  }

  [[nodiscard]] bool IsFull() const noexcept {
    return Size() == COMMAND_FIFO_SIZE;
  }

  [[nodiscard]] size_t Size() const noexcept {
    return m_write_index - m_read_index;
  }

  [[nodiscard]] u32 Peek() const {
    assert(!IsEmpty());
    return m_buf.at(m_read_index % COMMAND_FIFO_SIZE);
  }

  void Push(u32 value) {
    assert(!IsFull());
    m_buf.at(m_write_index++ % COMMAND_FIFO_SIZE) = value;
  }

  u32 Pop() {
    assert(!IsEmpty());
    return m_buf.at(m_read_index++ % COMMAND_FIFO_SIZE);
  }

  void Clear() noexcept { m_read_index = m_write_index; }

private:
  std::array<u32, COMMAND_FIFO_SIZE> m_buf{};
  u8 m_read_index{};
  u8 m_write_index{};
};

class Gpu {
public:
  Gpu() = default;

  [[nodiscard]] u32 ReadGp0() noexcept;
  [[nodiscard]] u32 ReadGp1() const noexcept;

  void WriteGp0(u32 word) noexcept;
  void WriteGp1(u32 word) noexcept;

  const std::array<u16, VRAM_SIZE>& Vram() const noexcept {
    static constexpr std::array<u16, VRAM_SIZE> EMPTY_VRAM{};
    if (m_stat.display_disable) {
      return EMPTY_VRAM;
    }
    return m_vram;
  }

private:
  enum class Textured : bool { No, Yes };
  enum class Transparent : bool { No, Yes };
  enum class RawTexture : bool { No, Yes };

  u16 GetPixel(u32 x, u32 y) const;
  void SetPixel(u32 x, u32 y, u16 color);

  u16 GetTexel(glm::ivec2 texcoord, glm::ivec2 clut,
               TextureColorDepth dept) const;

  Gp0State::Variant HandleGp0Command();
  Gp0State::Variant HandleRenderCommand(RenderCommand cmd);

  VramCopyFields InitializeDma();
  void ProcessVramToVramCopy();
  Gp0State::Variant ProcessCpuToVramCopy(u32 word, VramCopyFields& fields);
  u32 ProcessVramToCpuCopy(VramCopyFields& fields);

  void QuickFill(const RenderCommandBits& cmd);
  template <Textured, RawTexture, Transparent>
  void RenderRectangle(const RenderCommandBits& cmd);
  template <Textured, RawTexture, Transparent>
  void RasterizePixel(u32 x, u32 y, u16 color, glm::ivec2 clut_index,
                      glm::ivec2 texcoord);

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
  glm::ivec2 m_texture_window_mask{};
  glm::ivec2 m_texture_window_offset{};
  glm::ivec2 m_drawing_area_start{};
  glm::ivec2 m_drawing_area_end{};
  glm::ivec2 m_drawing_offset{};
  glm::ivec2 m_display_vram_start{};
  glm::ivec2 m_display_start{};
  glm::ivec2 m_display_end{};
};

} // namespace Core::Gpu
