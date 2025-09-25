#include "core/gpu.hpp"

#include <glm/common.hpp>

#include <algorithm>
#include <cstddef>
#include <cstring>

#include "common/defs.hpp"
#include "common/numeric.hpp"
#include "common/types.hpp"
#include "common/variant_helper.hpp"
#include "core/gpu_registers.hpp"

namespace Core::GPU {

u32 GPU::ReadGP0() noexcept {
    if (auto* state = std::get_if<GP0State::SendingData>(&m_gp0_state); state) {
        m_gpuread = ProcessVRAMToCPUDMA(state->copy_fields);
    } else if (m_gpuread_latch.has_value()) {
        m_gpuread = *std::exchange(m_gpuread_latch, std::nullopt);
    }
    return m_gpuread;
}

u32 GPU::ReadGP1() noexcept {
    GPUSTAT ret = m_stat;
    ret.ready_to_receive_cmd = true;
    ret.ready_to_receive_dma = true;
    ret.ready_to_send_vram = true;
    ret.vertical_resolution = VerticalResolution::Single;
    return ret.bits;
}

void GPU::WriteGP0(u32 word) noexcept {
    const auto visitor = Common::Overloads{
        [&](GP0State::WaitingForCommand& /*unused*/) -> GP0State::Variant {
            m_gp0_cmd[0] = word;
            return HandleGP0Command(word);
        },

        [&](GP0State::ReceivingArguments& state) -> GP0State::Variant {
            m_gp0_cmd[state.arg_idx] = word;

            const u32 remaining = state.args_remaining - 1;

            if (remaining == 0) {
                return HandleRenderCommand(state.cmd);
            }

            return GP0State::ReceivingArguments{
                .cmd = state.cmd,
                .arg_idx = state.arg_idx + 1,
                .args_remaining = remaining,
            };
        },

        [&](GP0State::ReceivingData& state) -> GP0State::Variant {
            return ProcessCPUToVRAMCopy(word, state.copy_fields);
        },

        [&](GP0State::SendingData& /*unused*/) -> GP0State::Variant {
            spdlog::error("GPU: Attempted to write to GP0 during VRAM-to-CPU DMA");
            std::abort();
        },
    };

    m_gp0_state = std::visit(visitor, m_gp0_state);
}

void GPU::WriteGP1(u32 word) noexcept {
    // spdlog::debug("GPU: GP1 {:08x}", word);
    const u8 opcode = (word >> 24) & 0x3F;
    switch (opcode) {
    case 0x00:
        m_gp0_state = GP0State::WaitingForCommand{};
        m_stat.bits = 0;
        m_texture_window_mask = {0, 0};
        m_texture_window_offset = {0, 0};
        m_drawing_area_start = {0, 0};
        m_drawing_area_end = {0, 0};
        m_drawing_offset = {0, 0};
        m_display_vram_start = {0, 0};
        m_display_start = {0x200, 0x10};
        m_display_end = {0xC00, 0x100};
        break;

    case 0x01:
        m_gp0_state = GP0State::WaitingForCommand{};
        break;

    case 0x02:
        m_stat.interrupt_request = false;
        break;

    case 0x03:
        m_stat.display_disable = (word & 1) != 0;
        break;

    case 0x04:
        m_stat.dma_direction = static_cast<DMADirection>(word & 3);
        break;

    case 0x05:
        m_display_vram_start.x = static_cast<s16>(word & 0x3FE);
        m_display_vram_start.y = static_cast<s16>((word >> 10) & 0x1FF);
        break;

    case 0x06:
        m_display_start.x = static_cast<s16>(word & 0xFFF);
        m_display_end.x = static_cast<s16>((word >> 12) & 0xFFF);
        break;

    case 0x07:
        m_display_start.y = static_cast<s16>(word & 0x3FF);
        m_display_end.y = static_cast<s16>((word >> 10) & 0x3FF);
        break;

    case 0x08:
        m_stat.horizontal_resolution_1 = word & 3;
        m_stat.horizontal_resolution_2 = (word >> 6) & 1;
        m_stat.vertical_resolution = static_cast<VerticalResolution>(((word >> 2) & 1) != 0);
        m_stat.video_mode = static_cast<VideoMode>(((word >> 3) & 1) != 0);
        m_stat.display_area_color_depth =
            static_cast<DisplayAreaColorDepth>(((word >> 4) & 1) != 0);
        m_stat.vertical_interlace = ((word >> 5) & 1) != 0;
        if (((word >> 7) & 1) != 0) {
            spdlog::error("GPU: Unsupported display mode");
            std::abort();
        }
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
            spdlog::error("GPU {}: Unimplemented GPUREAD Read Texture Window setting", __func__);
            std::abort();
        case 0x3:
            spdlog::error("GPU {}: Unimplemented GPUREAD Read Draw area top left", __func__);
            std::abort();
        case 0x4:
            spdlog::error("GPU {}: Unimplemented GPUREAD Read Draw area bottom right", __func__);
            std::abort();
        case 0x5:
            spdlog::error("GPU {}: Unimplemented GPUREAD Read Draw offset", __func__);
            std::abort();
        case 0x7:
            // // GPU Version
            m_gpuread_latch = 0x00000002;
            break;
        default:
            spdlog::error("GPU: {}: Unimplemented Read GPU internal register reg_index={:02x}",
                          __func__, reg_index);
            std::abort();
        }
        break;
    }

    default:
        spdlog::error("GPU: {}: Unhandled GP1 command {:08x}", __func__, word);
        std::abort();
    }
}

GP0State::Variant GPU::HandleGP0Command(u32 word) {
    switch (static_cast<u8>(word >> 29)) {
    case 0: {
        switch (static_cast<u8>(word >> 24)) {
        case 0x00:
            return GP0State::WaitingForCommand{};
        case 0x01:
            spdlog::error("GPU: {}: texture cache clear", __func__);
            std::abort();
            return GP0State::WaitingForCommand{};
        case 0x02:
            return GP0State::ReceivingArguments{
                .cmd = RenderCommand::QuickFill,
                .arg_idx = 1,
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
        return GP0State::ReceivingArguments{
            .cmd = RenderCommand::RenderRectangle,
            .arg_idx = 1,
            .args_remaining = 1 + static_cast<u32>(bits.rect_size == RectangleSize::Variable) +
                              static_cast<u32>(bits.is_textured)};
    }

    case 4:
        return GP0State::ReceivingArguments{
            .cmd = RenderCommand::VRAMToVRAMBlit,
            .arg_idx = 1,
            .args_remaining = 3,
        };

    case 5:
        return GP0State::ReceivingArguments{
            .cmd = RenderCommand::CPUToVRAMBlit,
            .arg_idx = 1,
            .args_remaining = 2,
        };

    case 6:
        return GP0State::ReceivingArguments{
            .cmd = RenderCommand::VRAMToCPUBlit,
            .arg_idx = 1,
            .args_remaining = 2,
        };

    case 7: {
        switch (static_cast<u8>(word >> 24)) {
        case 0xE1: {
            m_stat.texture_page_x_base = word & 0xF;
            m_stat.texture_page_y_base = (word >> 4) & 1;
            m_stat.semi_transparency = static_cast<SemiTransparency>((word >> 5) & 3);
            m_stat.texture_color_depth = static_cast<TextureColorDepth>((word >> 7) & 3);
            m_stat.dither_enable = ((word >> 9) & 1) != 0;
            m_stat.can_draw_to_display_area = ((word >> 10) & 1) != 0;
            m_stat.texture_disable = ((word >> 11) & 1) != 0;
            return GP0State::WaitingForCommand{};
        }

        case 0xE2: {
            m_texture_window_mask.x = static_cast<s32>(word & 0x1F);
            m_texture_window_mask.y = static_cast<s32>((word >> 5) & 0x1F);
            m_texture_window_offset.x = static_cast<s32>((word >> 10) & 0x1F);
            m_texture_window_offset.y = static_cast<s32>((word >> 15) & 0x1F);
            return GP0State::WaitingForCommand{};
        }

        case 0xE3: {
            m_drawing_area_start.x = static_cast<s32>(word & 0x3FF);
            m_drawing_area_start.y = static_cast<s32>((word >> 10) & 0x3FF);
            return GP0State::WaitingForCommand{};
        }

        case 0xE4: {
            m_drawing_area_end.x = static_cast<s32>(word & 0x3FF);
            m_drawing_area_end.y = static_cast<s32>((word >> 10) & 0x3FF);
            return GP0State::WaitingForCommand{};
        }

        case 0xE5: {
            m_drawing_offset.x = Common::SignExtend<11>(word & 0x7FF);
            m_drawing_offset.y = Common::SignExtend<11>((word >> 11) & 0x7FF);
            return GP0State::WaitingForCommand{};
        }

        case 0xE6: {
            m_stat.set_mask_while_drawing = (word & 1) != 0;
            m_stat.check_mask_before_drawing = (word & 2) != 0;
            return GP0State::WaitingForCommand{};
        }

        default:
            break;
        }
    }
    default:
        spdlog::error("GPU: {}: Unhandled GP0 command {:08x}", __func__, word);
        std::abort();
    }
}

GP0State::Variant GPU::HandleRenderCommand(RenderCommand cmd) {
    const auto cmd_bits = RenderCommandBits{m_gp0_cmd[0]};

    switch (cmd) {
    case RenderCommand::QuickFill: {
        QuickFill(cmd_bits);
        return GP0State::WaitingForCommand{};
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
                RenderRectangle<IsTextured::Yes, IsTransparent::Yes>(cmd_bits);
            } else {
                RenderRectangle<IsTextured::No, IsTransparent::Yes>(cmd_bits);
            }
        } else {
            RenderRectangle<IsTextured::No, IsTransparent::No>(cmd_bits);
        }
        return GP0State::WaitingForCommand{};
    }

    case RenderCommand::VRAMToVRAMBlit: {
        ProcessVRAMToVRAMDMA();
        return GP0State::WaitingForCommand{};
    }

    case RenderCommand::CPUToVRAMBlit: {
        return GP0State::ReceivingData{.copy_fields = InitializeDMA()};
    }

    case RenderCommand::VRAMToCPUBlit: {
        return GP0State::SendingData{.copy_fields = InitializeDMA()};
    }
    }
}

namespace {
glm::u16vec2 UnpackCoord(u32 word) {
    const auto x = word & 0x3FF;
    const auto y = (word >> 16) & 0x1FF;
    return {x, y};
};
}; // namespace

VRAMCopyFields GPU::InitializeDMA() const {
    glm::u16vec2 copy_size = UnpackCoord(m_gp0_cmd[2]);
    if (copy_size.x == 0) {
        copy_size.x = 1024;
    }
    if (copy_size.y == 0) {
        copy_size.y = 512;
    }

    return VRAMCopyFields{
        .vram_dest = UnpackCoord(m_gp0_cmd[1]),
        .copy_size = copy_size,
        .curr_pos = {0, 0},
        .halfwords_remaining = static_cast<u32>(((copy_size.x * copy_size.y) + 1) & ~1),
    };
}

void GPU::ProcessVRAMToVRAMDMA() {
    const glm::u16vec2 src = UnpackCoord(m_gp0_cmd[1]);
    const glm::u16vec2 dst = UnpackCoord(m_gp0_cmd[2]);

    glm::u16vec2 size = UnpackCoord(m_gp0_cmd[3]);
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

GP0State::Variant GPU::ProcessCPUToVRAMCopy(u32 word, VRAMCopyFields& fields) {
    for (int i = 0; i < 2; ++i) {
        const u16 halfword = word >> (16 * i);
        const size_t vram_x = (fields.vram_dest.x + fields.curr_pos.x) & 0x3FF;
        const size_t vram_y = (fields.vram_dest.y + fields.curr_pos.y) & 0x1FF;

        SetPixel(vram_x, vram_y, halfword);

        fields.halfwords_remaining--;

        if (++fields.curr_pos.x == fields.copy_size.x) {
            fields.curr_pos.x = 0;

            if (++fields.curr_pos.y == fields.copy_size.y) {
                return GP0State::WaitingForCommand{};
            }
        }
    }

    if (fields.halfwords_remaining == 0) {
        return GP0State::WaitingForCommand{};
    }

    return GP0State::ReceivingData{fields};
}

u32 GPU::ProcessVRAMToCPUDMA(VRAMCopyFields& fields) {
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
        m_gp0_state = GP0State::WaitingForCommand{};
    } else {
        m_gp0_state = GP0State::SendingData(fields);
    }

    return word;
}

namespace {
u16 RGB24To15(u32 color) {
    const u8 r5 = ((color >> 0) & 0xFF) >> 3;
    const u8 g5 = ((color >> 8) & 0xFF) >> 3;
    const u8 b5 = ((color >> 16) & 0xFF) >> 3;

    return r5 | (g5 << 5) | (b5 << 10);
}
} // namespace

void GPU::QuickFill(const RenderCommandBits& cmd) {
    const glm::uvec2 pos = {(m_gp0_cmd[1] & 0xFFFF) & 0x3F0, (m_gp0_cmd[1] >> 16) & 0x1FF};
    const glm::uvec2 size = {(((m_gp0_cmd[2] & 0xFFFF) & 0x3FF) + 0x0F) & ~0x0F,
                             (m_gp0_cmd[2] >> 16) & 0x1FF};

    const u16 color = RGB24To15(cmd.first_vertex_color);

    for (u32 y = pos.y; y < (pos.y + size.y); ++y) {
        for (u32 x = pos.x; x < (pos.x + size.x); ++x) {
            if ((0 <= x && x < VRAM_WIDTH) && (0 <= y && y < VRAM_HEIGHT)) {
                SetPixel(x, y, color);
            }
        }
    }
}

namespace {
std::pair<glm::ivec2, glm::ivec2> UnpackCLUTIndexAndUV(u32 word) {
    const glm::ivec2 clut_index = {(((word >> 16)) & 0x3F) << 4, (word >> 16)};
    const glm::ivec2 uv = {word & 0xFF, (word >> 8) & 0xFF};
    return {clut_index, uv};
};
}; // namespace

template <GPU::IsTextured textured, GPU::IsTransparent transparent>
void GPU::RenderRectangle(const RenderCommandBits& cmd) {
    const glm::ivec2 pos = {Common::SignExtend<11>(m_gp0_cmd[1]),
                            Common::SignExtend<11>(m_gp0_cmd[1] >> 16)};

    if ((pos.x <= -1024 || pos.x >= 1024) || (pos.y <= -512 || pos.y >= 512)) {
        return;
    }

    const auto size = [&] -> glm::ivec2 {
        switch (cmd.rect_size.Value()) {
        case RectangleSize::Variable: {
            const auto x = static_cast<s32>(m_gp0_cmd[2] & 0xFFFF);
            const auto y = static_cast<s32>(m_gp0_cmd[2] >> 16);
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

    const glm::ivec2 start = glm::max(m_drawing_offset + pos, m_drawing_area_start);
    const glm::ivec2 end = glm::min(start + size - 1, m_drawing_area_end);

    const u16 color = RGB24To15(cmd.first_vertex_color);

    for (s32 y = start.y; y <= end.y; ++y) {
        for (s32 x = start.x; x <= end.x; ++x) {
            if constexpr (textured == IsTextured::Yes) {
                const auto [clut_index, uv] = UnpackCLUTIndexAndUV(m_gp0_cmd[3]);
                RasterizePixel<textured, transparent>(x, y, color, clut_index, uv);
            } else {
                RasterizePixel<textured, transparent>(x, y, color, {}, {});
            }
        }
    }
} // namespace Core::GPU

ALWAYS_INLINE u16 GPU::GetPixel(u32 x, u32 y) const {
    return m_vram[(y * VRAM_WIDTH) + x];
}

ALWAYS_INLINE void GPU::SetPixel(u32 x, u32 y, u16 color) {
    m_vram[(y * VRAM_WIDTH) + x] = color;
}

namespace {
u16 ApplySemiTransparency(u16 back_color, u16 front_color, SemiTransparency mode) {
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
} // namespace

template <GPU::IsTextured is_textured, GPU::IsTransparent is_transparent>
void GPU::RasterizePixel(u32 x, u32 y, u16 color, glm::ivec2 clut_index, glm::ivec2 texcoord) {
    u16 draw_color = color;

    if constexpr (is_textured == IsTextured::Yes) {
        texcoord &= ~(m_texture_window_mask << 3) |
                    ((m_texture_window_offset & m_texture_window_mask) << 3);

        u16 texture_color{};
        switch (m_stat.texture_color_depth) {
        case TextureColorDepth::Bits4: {
            break;
        }
        case TextureColorDepth::Bits8: {
            break;
        }
        case TextureColorDepth::Bits15: {
            const u32 x = (m_stat.GetTexturePageXBase() + texcoord.x) % VRAM_WIDTH;
            const u32 y = (m_stat.GetTexturePageYBase() + texcoord.y) % VRAM_HEIGHT;
            texture_color = GetPixel(x, y);
            break;
        }
        default:
            break;
        }

        draw_color = texture_color;
    }

    if constexpr (is_transparent == IsTransparent::Yes) {
        const u16 back_color = GetPixel(x, y);
        draw_color = ApplySemiTransparency(back_color, draw_color, m_stat.semi_transparency);
    }

    SetPixel(x, y, draw_color);
}

} // namespace Core::GPU
