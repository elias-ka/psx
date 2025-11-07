#include "core/gpu/gpu.hpp"

#include <glm/common.hpp>
#include <glm/vec2.hpp>

#include <algorithm>
#include <cstring>

#include "common/bit_ops.hpp"
#include "common/defs.hpp"
#include "common/types.hpp"
#include "common/variant_helper.hpp"
#include "core/gpu/registers.hpp"

namespace Core::Gpu {

u32 Gpu::ReadGp0() noexcept {
  if (auto* state = std::get_if<Gp0State::SendingData>(&m_gp0_state); state) {
    m_gpuread = ProcessVramToCpuCopy(state->copy_fields);
  } else if (m_gpuread_latch.has_value()) {
    m_gpuread = *std::exchange(m_gpuread_latch, std::nullopt);
  }
  return m_gpuread;
}

u32 Gpu::ReadGp1() const noexcept {
  GpuStat ret = m_stat;
  ret.ready_to_receive_cmd = true;
  ret.ready_to_receive_dma = true;
  ret.ready_to_send_vram = true;
  ret.vertical_resolution = VerticalResolution::Single;
  return ret.bits;
}

void Gpu::WriteGp0(u32 word) noexcept {
  m_gp0_state = Common::Match(
      m_gp0_state,
      [&](Gp0State::WaitingForCommand& /*unused*/) -> Gp0State::Variant {
        m_command_fifo.Clear();
        m_command_fifo.Push(word);
        return HandleGp0Command();
      },

      [&](const Gp0State::ReceivingArguments& state) -> Gp0State::Variant {
        m_command_fifo.Push(word);

        const u32 args_remaining = state.args_remaining - 1;

        if (args_remaining == 0) {
          return HandleRenderCommand(state.cmd);
        }

        return Gp0State::ReceivingArguments{
            .cmd = state.cmd,
            .args_remaining = args_remaining,
        };
      },

      [&](Gp0State::ReceivingData& state) -> Gp0State::Variant {
        return ProcessCpuToVramCopy(word, state.copy_fields);
      },

      [&](Gp0State::SendingData& /*unused*/) -> Gp0State::Variant {
        spdlog::error("GPU: Attempted to write to GP0 during VRAM-to-CPU DMA");
        std::abort();
      });
}

void Gpu::WriteGp1(u32 word) noexcept {
  // spdlog::debug("GPU: GP1 {:08x}", word);
  const u8 opcode = (word >> 24) & 0x3F;
  switch (opcode) {
  case 0x00:
    SoftReset();
    break;
  case 0x01:
    ResetCommandBuffer();
    break;
  case 0x02:
    AcknowledgeInterrupt();
    break;
  case 0x03:
    SetDisplayEnable(word);
    break;
  case 0x04:
    SetDmaDirection(word);
    break;
  case 0x05:
    SetDisplayVramStart(word);
    break;
  case 0x06:
    SetDisplayRangeHorizontal(word);
    break;
  case 0x07:
    SetDisplayRangeVertical(word);
    break;
  case 0x08:
    SetDisplayMode(word);
    break;
  case 0x10:
  case 0x11:
  case 0x12:
  case 0x13:
  case 0x14:
  case 0x15:
  case 0x16:
  case 0x17:
  case 0x18:
  case 0x19:
  case 0x1A:
  case 0x1B:
  case 0x1C:
  case 0x1D:
  case 0x1E:
  case 0x1F: {
    const u8 reg_index = word & 0b111;
    ReadInternalRegister(reg_index);
    break;
  }
  default:
    spdlog::error("GPU: {}: Unhandled GP1 command {:08x}", __func__, word);
    std::abort();
  }
}

Gp0State::Variant Gpu::HandleGp0Command() {
  const u32 word = m_command_fifo.Peek();
  switch (static_cast<u8>(word >> 29)) {
  case 0: {
    switch (static_cast<u8>(word >> 24)) {
    case 0x00:
      return Gp0State::WaitingForCommand{};
    case 0x01:
      spdlog::error("GPU: {}: texture cache clear", __func__);
      std::abort();
      return Gp0State::WaitingForCommand{};
    case 0x02:
      return Gp0State::ReceivingArguments{
          .cmd = RenderCommand::QuickFill,
          .args_remaining = 2,
      };
    case 0x1F:
      spdlog::error("GPU: {}: Unimplemented interrupt request", __func__);
      std::abort();
      break;
    default:
      spdlog::error("GPU: {}: Unhandled GP0 command {:08x}", __func__, word);
      std::abort();
    }
  }

  case 1: {
    spdlog::error("GPU: {}: Unimplemented draw polygon", __func__);
    std::abort();
  }

  case 2: {
    spdlog::error("GPU: {}: Unimplemented draw line", __func__);
    std::abort();
  }

  case 3: {
    const RenderCommandBits bits{word};
    return Gp0State::ReceivingArguments{
        .cmd = RenderCommand::RenderRectangle,
        .args_remaining =
            1 + static_cast<u32>(bits.rect_size == RectangleSize::Variable) +
            static_cast<u32>(bits.is_textured)};
  }

  case 4:
    return Gp0State::ReceivingArguments{
        .cmd = RenderCommand::VRAMToVRAMCopy,
        .args_remaining = 3,
    };

  case 5:
    return Gp0State::ReceivingArguments{
        .cmd = RenderCommand::CPUToVRAMCopy,
        .args_remaining = 2,
    };

  case 6:
    return Gp0State::ReceivingArguments{
        .cmd = RenderCommand::VRAMToCPUCopy,
        .args_remaining = 2,
    };

  case 7: {
    switch (static_cast<u8>(word >> 24)) {
    case 0xE1:
      SetDrawMode(word);
      break;
    case 0xE2:
      SetTextureWindow(word);
      break;
    case 0xE3:
      SetDrawingAreaStart(word);
      break;
    case 0xE4:
      SetDrawingAreaEnd(word);
      break;
    case 0xE5:
      SetDrawingOffset(word);
      break;
    case 0xE6:
      SetMaskBit(word);
      break;
    default:
      break;
    }
    return Gp0State::WaitingForCommand{};
  }
  default:
    spdlog::error("GPU: {}: Unhandled GP0 command {:08x}", __func__, word);
    std::abort();
  }
}

Gp0State::Variant Gpu::HandleRenderCommand(RenderCommand cmd) {
  const auto cmd_bits = RenderCommandBits{m_command_fifo.Pop()};

  switch (cmd) {
  case RenderCommand::QuickFill: {
    QuickFill(cmd_bits);
    return Gp0State::WaitingForCommand{};
  }

  case RenderCommand::RenderPolygon: {
    spdlog::error("GPU: {}: Unimplemented render poly", __func__);
    std::abort();
  }

  case RenderCommand::RenderLine: {
    spdlog::error("GPU: {}: Unimplemented render line", __func__);
    std::abort();
  }

  case RenderCommand::RenderRectangle: {
    // FIXME: Figure out a better way to handle this as it'll get even worse.
    if (cmd_bits.is_semi_transparent) {
      if (cmd_bits.is_textured) {
        if (cmd_bits.texture_mode == TextureMode::Raw) {
          RenderRectangle<Textured::Yes, RawTexture::Yes, Transparent::Yes>(
              cmd_bits);
        }
        RenderRectangle<Textured::Yes, RawTexture::No, Transparent::Yes>(
            cmd_bits);
      } else {
        RenderRectangle<Textured::No, RawTexture::No, Transparent::Yes>(
            cmd_bits);
      }
    } else {
      RenderRectangle<Textured::No, RawTexture::No, Transparent::No>(cmd_bits);
    }
    return Gp0State::WaitingForCommand{};
  }

  case RenderCommand::VRAMToVRAMCopy: {
    ProcessVramToVramCopy();
    return Gp0State::WaitingForCommand{};
  }

  case RenderCommand::CPUToVRAMCopy: {
    return Gp0State::ReceivingData{.copy_fields = InitializeDma()};
  }

  case RenderCommand::VRAMToCPUCopy: {
    return Gp0State::SendingData{.copy_fields = InitializeDma()};
  }
  }
}

static glm::u16vec2 UnpackCoord(u32 word) {
  const auto x = word & 0x3FF;
  const auto y = (word >> 16) & 0x1FF;
  return {x, y};
};

VramCopyFields Gpu::InitializeDma() {
  const glm::u16vec2 vram_dest = UnpackCoord(m_command_fifo.Pop());

  glm::u16vec2 copy_size = UnpackCoord(m_command_fifo.Pop());
  if (copy_size.x == 0) {
    copy_size.x = 1024;
  }
  if (copy_size.y == 0) {
    copy_size.y = 512;
  }

  return VramCopyFields{
      .vram_dest = vram_dest,
      .copy_size = copy_size,
      .curr_pos = {0, 0},
      .halfwords_remaining =
          static_cast<u32>(((copy_size.x * copy_size.y) + 1) & ~1),
  };
}

void Gpu::ProcessVramToVramCopy() {
  const glm::u16vec2 src = UnpackCoord(m_command_fifo.Pop());
  const glm::u16vec2 dst = UnpackCoord(m_command_fifo.Pop());

  glm::u16vec2 size = UnpackCoord(m_command_fifo.Pop());
  size.x = ((size.x - 1) & 0x3FF) + 1;
  size.y = ((size.y - 1) & 0x1FF) + 1;

  const size_t row_bytes = static_cast<size_t>(size.x) * sizeof(m_vram[0]);
  size_t src_addr = (src.y * VRAM_WIDTH) + src.x;
  size_t dst_addr = (dst.y * VRAM_WIDTH) + dst.x;

  for (u16 y = 0; y < size.y; ++y) {
    std::memmove(&m_vram[dst_addr], &m_vram[src_addr], row_bytes);
    src_addr += VRAM_WIDTH;
    dst_addr += VRAM_WIDTH;
  }
}

Gp0State::Variant Gpu::ProcessCpuToVramCopy(u32 word, VramCopyFields& fields) {
  for (int i = 0; i < 2; ++i) {
    const u16 halfword = word >> (16 * i);
    const size_t vram_x = (fields.vram_dest.x + fields.curr_pos.x) & 0x3FF;
    const size_t vram_y = (fields.vram_dest.y + fields.curr_pos.y) & 0x1FF;

    SetPixel(vram_x, vram_y, halfword);

    fields.halfwords_remaining--;

    if (++fields.curr_pos.x == fields.copy_size.x) {
      fields.curr_pos.x = 0;

      if (++fields.curr_pos.y == fields.copy_size.y) {
        return Gp0State::WaitingForCommand{};
      }
    }
  }

  if (fields.halfwords_remaining == 0) {
    return Gp0State::WaitingForCommand{};
  }

  return Gp0State::ReceivingData{fields};
}

u32 Gpu::ProcessVramToCpuCopy(VramCopyFields& fields) {
  u32 word{};

  for (int i = 0; i < 2; ++i) {
    const size_t vram_x = (fields.vram_dest.x + fields.curr_pos.x) & 0x3FF;
    const size_t vram_y = (fields.vram_dest.y + fields.curr_pos.y) & 0x1FF;

    const u16 halfword = GetPixel(vram_x, vram_y);
    word |= static_cast<u32>(halfword) << (16 * i);

    fields.halfwords_remaining--;

    if (++fields.curr_pos.x == fields.copy_size.x) {
      fields.curr_pos.x = 0;

      if (++fields.curr_pos.y == fields.copy_size.y) {
        fields.curr_pos.y = 0;
        break;
      }
    }
  }

  if (fields.halfwords_remaining == 0) {
    m_gp0_state = Gp0State::WaitingForCommand{};
  } else {
    m_gp0_state = Gp0State::SendingData(fields);
  }

  return word;
}

static u16 RGB24To15(u32 color) {
  const u8 r5 = ((color >> 0) & 0xFF) >> 3;
  const u8 g5 = ((color >> 8) & 0xFF) >> 3;
  const u8 b5 = ((color >> 16) & 0xFF) >> 3;

  return r5 | (g5 << 5) | (b5 << 10);
}

void Gpu::QuickFill(const RenderCommandBits& cmd) {
  const u32 pos_word = m_command_fifo.Pop();
  const glm::uvec2 pos = {(pos_word & 0xFFFF) & 0x3F0,
                          (pos_word >> 16) & 0x1FF};

  const u32 size_word = m_command_fifo.Pop();
  const glm::uvec2 size = {(((size_word & 0xFFFF) & 0x3FF) + 0x0F) & ~0x0F,
                           (size_word >> 16) & 0x1FF};

  const u16 color = RGB24To15(cmd.first_vertex_color);

  for (u32 y = pos.y; y < (pos.y + size.y); ++y) {
    for (u32 x = pos.x; x < (pos.x + size.x); ++x) {
      if (x < VRAM_WIDTH && y < VRAM_HEIGHT) {
        SetPixel(x, y, color);
      }
    }
  }
}

static std::pair<glm::ivec2, glm::ivec2> UnpackClutIndexAndUv(u32 word) {
  const glm::ivec2 clut_index = {(((word >> 16)) & 0x3F) << 4, (word >> 16)};
  const glm::ivec2 uv = {word & 0xFF, (word >> 8) & 0xFF};
  return {clut_index, uv};
};

template <Gpu::Textured textured, Gpu::RawTexture raw_texture,
          Gpu::Transparent transparent>
void Gpu::RenderRectangle(const RenderCommandBits& cmd) {
  const u32 pos_word = m_command_fifo.Pop();
  const glm::ivec2 pos = {Common::SignExtend<11>(pos_word),
                          Common::SignExtend<11>(pos_word >> 16)};

  if ((pos.x <= -1024 || pos.x >= 1024) || (pos.y <= -512 || pos.y >= 512)) {
    return;
  }

  const auto size = [&] -> glm::ivec2 {
    switch (cmd.rect_size.Value()) {
    case RectangleSize::Variable: {
      const auto yx = m_command_fifo.Pop();
      const auto x = static_cast<s32>(yx & 0xFFFF);
      const auto y = static_cast<s32>(yx >> 16);
      return {std::clamp(x, 0, 1023), std::clamp(y, 0, 511)};
    }
    case RectangleSize::SinglePixel:
      return {1, 1};
    case RectangleSize::Sprite8x8:
      return {8, 8};
    case RectangleSize::Sprite16x16:
      return {16, 16};
    }
  }();

  const glm::ivec2 start =
      glm::max(m_drawing_offset + pos, m_drawing_area_start);
  const glm::ivec2 end = glm::min(start + size - 1, m_drawing_area_end);

  const u16 color = RGB24To15(cmd.first_vertex_color);

  [[maybe_unused]] glm::ivec2 clut{};
  [[maybe_unused]] glm::ivec2 uv{};
  if constexpr (textured == Textured::Yes) {
    std::tie(clut, uv) = UnpackClutIndexAndUv(m_command_fifo.Pop());
  }

  for (s32 y = start.y; y <= end.y; ++y) {
    for (s32 x = start.x; x <= end.x; ++x) {
      RasterizePixel<textured, raw_texture, transparent>(x, y, color, clut, uv);
    }
  }
}

FORCE_INLINE u16 Gpu::GetPixel(u32 x, u32 y) const {
  return m_vram[(y * VRAM_WIDTH) + x];
}

FORCE_INLINE void Gpu::SetPixel(u32 x, u32 y, u16 color) {
  m_vram[(y * VRAM_WIDTH) + x] = color;
}

u16 Gpu::GetTexel(glm::ivec2 texcoord, glm::ivec2 clut,
                  TextureColorDepth depth) const {
  const s32 off_x = m_texture_window_offset.x;
  const s32 off_y = m_texture_window_offset.y;
  const s32 mask_x = m_texture_window_mask.x;
  const s32 mask_y = m_texture_window_mask.y;

  texcoord.x = (texcoord.x & ~mask_x) | (off_x & mask_x);
  texcoord.y = (texcoord.y & ~mask_y) | (off_y & mask_y);

  const u32 base_x = m_stat.TexturePageBaseX();
  const u32 base_y = m_stat.TexturePageBaseY();

  switch (depth) {
  case TextureColorDepth::Bits4: {
    const u16 tex_x = (base_x + (texcoord.x / 4)) % VRAM_WIDTH;
    const u16 tex_y = (base_y + texcoord.y) % VRAM_HEIGHT;
    const u16 texel = GetPixel(tex_x, tex_y);
    const u16 palette_index = (texel >> (texcoord.x & 3) * 4) & 0xF;
    return GetPixel(clut.x + palette_index, clut.y);
  }
  case TextureColorDepth::Bits8: {
    const u16 tex_x = (base_x + (texcoord.x / 2)) % VRAM_WIDTH;
    const u16 tex_y = (base_y + texcoord.y) % VRAM_HEIGHT;
    const u16 texel = GetPixel(tex_x, tex_y);
    const u16 palette_index = (texel >> (texcoord.x & 1) * 8) & 0xFF;
    return GetPixel(clut.x + palette_index, clut.y);
  }
  case TextureColorDepth::Bits15: {
    const u16 tex_x = (base_x + texcoord.x) % VRAM_WIDTH;
    const u16 tex_y = (base_y + texcoord.y) % VRAM_HEIGHT;
    return GetPixel(tex_x, tex_y);
  }
  default: {
    spdlog::error("GPU: {}: Invalid TextureColorDepth value", __func__);
    std::abort();
  }
  }
}

static u16 ApplySemiTransparency(u16 back_color, u16 front_color,
                                 SemiTransparency mode) {
  // FIXME: I think these calculations should be done in RGB24 instead of RGB15.
  const s32 br = (back_color >> 0) & 0x1F;
  const s32 bg = (back_color >> 5) & 0x1F;
  const s32 bb = (back_color >> 10) & 0x1F;

  const s32 fr = (front_color >> 0) & 0x1F;
  const s32 fg = (front_color >> 5) & 0x1F;
  const s32 fb = (front_color >> 10) & 0x1F;

  s32 r = 0;
  s32 g = 0;
  s32 b = 0;

  switch (mode) {
  case SemiTransparency::HalfBackPlusHalfFront:
    r = std::min((br + fr) / 2, 31);
    g = std::min((bg + fg) / 2, 31);
    b = std::min((bb + fb) / 2, 31);
    break;
  case SemiTransparency::BackPlusFront:
    r = std::min(br + fr, 31);
    g = std::min(bg + fg, 31);
    b = std::min(bb + fb, 31);
    break;
  case SemiTransparency::BackMinusFront:
    r = std::max(br - fr, 0);
    g = std::max(bg - fg, 0);
    b = std::max(bb - fb, 0);
    break;
  case SemiTransparency::BackPlusQuarterFront:
    r = std::min(br + (fr / 4), 31);
    g = std::min(bg + (fg / 4), 31);
    b = std::min(bb + (fb / 4), 31);
    break;
  }

  return (r & 0x1F) | ((g & 0x1F) << 5) | ((b & 0x1F) << 10);
}

template <Gpu::Textured textured, Gpu::RawTexture raw_texture,
          Gpu::Transparent transparent>
void Gpu::RasterizePixel(u32 x, u32 y, u16 color, glm::ivec2 clut,
                         glm::ivec2 texcoord) {
  u16 draw_color = color;

  if constexpr (textured == Textured::Yes) {
    const u16 texel = GetTexel(texcoord, clut, m_stat.texture_color_depth);
    if (texel == 0) {
      return;
    }

    if constexpr (raw_texture == RawTexture::Yes) {
      draw_color = texel;
    } else {
      // dither
    }
  }

  if constexpr (transparent == Transparent::Yes) {
    const u16 back_color = GetPixel(x, y);
    draw_color =
        ApplySemiTransparency(back_color, draw_color, m_stat.semi_transparency);
  }

  if (m_stat.check_mask_before_drawing) {
    if ((draw_color & 0x8000) != 0) {
      return;
    }
  }

  if (m_stat.set_mask_while_drawing) {
    draw_color |= 0x8000;
  }

  SetPixel(x, y, draw_color);
}

FORCE_INLINE void Gpu::SetDrawMode(u32 word) {
  m_stat.texture_page_x_base = word & 0xF;
  m_stat.texture_page_y_base = (word >> 4) & 1;
  m_stat.semi_transparency = static_cast<SemiTransparency>((word >> 5) & 3);
  m_stat.texture_color_depth = static_cast<TextureColorDepth>((word >> 7) & 3);
  m_stat.dither_enable = ((word >> 9) & 1) != 0;
  m_stat.can_draw_to_display_area = ((word >> 10) & 1) != 0;
  m_stat.texture_disable = ((word >> 11) & 1) != 0;
}

FORCE_INLINE void Gpu::SetTextureWindow(u32 word) {
  m_texture_window_mask.x = static_cast<s32>(word & 0x1F);
  m_texture_window_mask.y = static_cast<s32>((word >> 5) & 0x1F);
  m_texture_window_offset.x = static_cast<s32>((word >> 10) & 0x1F);
  m_texture_window_offset.y = static_cast<s32>((word >> 15) & 0x1F);
}

FORCE_INLINE void Gpu::SetDrawingAreaStart(u32 word) {
  m_drawing_area_start.x = static_cast<s32>(word & 0x3FF);
  m_drawing_area_start.y = static_cast<s32>((word >> 10) & 0x3FF);
}

FORCE_INLINE void Gpu::SetDrawingAreaEnd(u32 word) {
  m_drawing_area_end.x = static_cast<s32>(word & 0x3FF);
  m_drawing_area_end.y = static_cast<s32>((word >> 10) & 0x3FF);
}

FORCE_INLINE void Gpu::SetDrawingOffset(u32 word) {
  m_drawing_offset.x = Common::SignExtend<11>(word & 0x7FF);
  m_drawing_offset.y = Common::SignExtend<11>((word >> 11) & 0x7FF);
}

FORCE_INLINE void Gpu::SetMaskBit(u32 word) {
  m_stat.set_mask_while_drawing = (word & 1) != 0;
  m_stat.check_mask_before_drawing = (word & 2) != 0;
}

FORCE_INLINE void Gpu::SoftReset() {
  m_gp0_state = Gp0State::WaitingForCommand{};
  m_stat.bits = 0;
  m_texture_window_mask = {0, 0};
  m_texture_window_offset = {0, 0};
  m_drawing_area_start = {0, 0};
  m_drawing_area_end = {0, 0};
  m_drawing_offset = {0, 0};
  m_display_vram_start = {0, 0};
  m_display_start = {0x200, 0x10};
  m_display_end = {0xC00, 0x100};
}

FORCE_INLINE void Gpu::ResetCommandBuffer() {
  m_gp0_state = Gp0State::WaitingForCommand{};
}

FORCE_INLINE void Gpu::AcknowledgeInterrupt() {
  m_stat.interrupt_request = false;
}

FORCE_INLINE void Gpu::SetDisplayEnable(u32 word) {
  m_stat.display_disable = (word & 1) != 0;
}

FORCE_INLINE void Gpu::SetDmaDirection(u32 word) {
  m_stat.dma_direction = static_cast<DmaDirection>(word & 3);
}

FORCE_INLINE void Gpu::SetDisplayVramStart(u32 word) {
  m_display_vram_start.x = static_cast<s16>(word & 0x3FE);
  m_display_vram_start.y = static_cast<s16>((word >> 10) & 0x1FF);
}

FORCE_INLINE void Gpu::SetDisplayRangeHorizontal(u32 word) {
  m_display_start.x = static_cast<s16>(word & 0xFFF);
  m_display_end.x = static_cast<s16>((word >> 12) & 0xFFF);
}

FORCE_INLINE void Gpu::SetDisplayRangeVertical(u32 word) {
  m_display_start.y = static_cast<s16>(word & 0x3FF);
  m_display_end.y = static_cast<s16>((word >> 10) & 0x3FF);
}

FORCE_INLINE void Gpu::SetDisplayMode(u32 word) {
  m_stat.horizontal_resolution_1 = word & 3;
  m_stat.horizontal_resolution_2 = (word >> 6) & 1;
  m_stat.vertical_resolution =
      static_cast<VerticalResolution>(((word >> 2) & 1) != 0);
  m_stat.video_mode = static_cast<VideoMode>(((word >> 3) & 1) != 0);
  m_stat.display_area_color_depth =
      static_cast<DisplayAreaColorDepth>(((word >> 4) & 1) != 0);
  m_stat.vertical_interlace = ((word >> 5) & 1) != 0;
  if (((word >> 7) & 1) != 0) {
    spdlog::error("GPU: Unsupported display mode");
    std::abort();
  }
}

FORCE_INLINE void Gpu::ReadInternalRegister(u8 reg_index) {
  switch (reg_index) {
  case 0x0:
  case 0x1:
  case 0x6:
  case 0x9:
  case 0xA:
  case 0xB:
  case 0xC:
  case 0xD:
  case 0xE:
  case 0xF:
    // Old value in GPUREAD remains unchanged
    return;
  case 0x2:
    spdlog::error("GPU {}: Unimplemented GPUREAD Read Texture Window setting",
                  __func__);
    std::abort();
  case 0x3:
    spdlog::error("GPU {}: Unimplemented GPUREAD Read Draw area top left",
                  __func__);
    std::abort();
  case 0x4:
    spdlog::error("GPU {}: Unimplemented GPUREAD Read Draw area bottom right",
                  __func__);
    std::abort();
  case 0x5:
    spdlog::error("GPU {}: Unimplemented GPUREAD Read Draw offset", __func__);
    std::abort();
  case 0x7:
    // // GPU Version
    m_gpuread_latch = 0x00000002;
    break;
  default:
    spdlog::error(
        "GPU: {}: Unimplemented Read GPU internal register reg_index={:02x}",
        __func__, reg_index);
    std::abort();
  }
}

} // namespace Core::Gpu
