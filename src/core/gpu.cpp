#include "core/gpu.hpp"

#include <algorithm>
#include <cstddef>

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
        m_texture_window_mask_x = 0;
        m_texture_window_mask_y = 0;
        m_texture_window_offset_x = 0;
        m_texture_window_offset_y = 0;
        m_drawing_area_top = 0;
        m_drawing_area_left = 0;
        m_drawing_area_bottom = 0;
        m_drawing_area_right = 0;
        m_drawing_offset_x = 0;
        m_drawing_offset_y = 0;
        m_display_vram_start_x = 0;
        m_display_vram_start_y = 0;
        m_display_x1 = 0x200;
        m_display_x2 = 0xC00;
        m_display_y1 = 0x10;
        m_display_y2 = 0x100;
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
        m_display_vram_start_x = static_cast<u16>(word & 0x3FE);
        m_display_vram_start_y = static_cast<u16>((word >> 10) & 0x1FF);
        break;

    case 0x06:
        m_display_x1 = static_cast<u16>(word & 0xFFF);
        m_display_x2 = static_cast<u16>((word >> 12) & 0xFFF);
        break;

    case 0x07:
        m_display_y1 = static_cast<u16>(word & 0x3FF);
        m_display_y2 = static_cast<u16>((word >> 10) & 0x3FF);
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
            .args_remaining = 1U + static_cast<u32>(bits.rect_size == RectangleSize::Variable) +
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
            m_texture_window_mask_x = word & 0x1F;
            m_texture_window_mask_y = (word >> 5) & 0x1F;
            m_texture_window_offset_x = (word >> 10) & 0x1F;
            m_texture_window_offset_y = (word >> 15) & 0x1F;
            return GP0State::WaitingForCommand{};
        }

        case 0xE3: {
            m_drawing_area_top = (word >> 10) & 0x3FF;
            m_drawing_area_left = word & 0x3FF;
            return GP0State::WaitingForCommand{};
        }

        case 0xE4: {
            m_drawing_area_bottom = (word >> 10) & 0x3FF;
            m_drawing_area_right = word & 0x3FF;
            return GP0State::WaitingForCommand{};
        }

        case 0xE5: {
            m_drawing_offset_x = Common::SignExtend<11>(word & 0x7FF);
            m_drawing_offset_y = Common::SignExtend<11>((word >> 11) & 0x7FF);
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
        if (cmd_bits.is_semi_transparent) {
            RenderRectangle<IsTransparent::Yes>(cmd_bits);
        } else {
            RenderRectangle<IsTransparent::No>(cmd_bits);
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

VRAMCopyFields GPU::InitializeDMA() const {
    const u16 vram_dest_x = m_gp0_cmd[1] & 0x3FF;
    const u16 vram_dest_y = (m_gp0_cmd[1] >> 16) & 0x1FF;

    u16 copy_width = m_gp0_cmd[2] & 0x3FF;
    if (copy_width == 0) {
        copy_width = 1024;
    }

    u16 copy_height = (m_gp0_cmd[2] >> 16) & 0x1FF;
    if (copy_height == 0) {
        copy_height = 512;
    }

    return VRAMCopyFields{
        .vram_dest_x = vram_dest_x,
        .vram_dest_y = vram_dest_y,
        .copy_width = copy_width,
        .copy_height = copy_height,
        .current_row = 0,
        .current_col = 0,
        .halfwords_remaining = static_cast<u32>(((copy_width * copy_height) + 1) & ~1),
    };
}

void GPU::ProcessVRAMToVRAMDMA() {
    const u16 src_x = m_gp0_cmd[1] & 0x3FF;
    const u16 src_y = (m_gp0_cmd[1] >> 16) & 0x1FF;

    const u16 dst_x = m_gp0_cmd[2] & 0x3FF;
    const u16 dst_y = (m_gp0_cmd[2] >> 16) & 0x1FF;

    const u16 size_x = (((m_gp0_cmd[3] & 0x3FF) - 1) & 0x3FF) + 1;
    const u16 size_y = ((((m_gp0_cmd[3] >> 16) & 0x1FF) - 1) & 0x1FF) + 1;

    for (u16 y = 0; y < size_y; ++y) {
        const size_t src_addr = ((src_y + y) * VRAM_WIDTH) + src_x;
        const size_t dst_addr = ((dst_y + y) * VRAM_WIDTH) + dst_x;
        const size_t row_bytes = static_cast<size_t>(size_x) * sizeof(m_vram[0]);
        std::memmove(&m_vram[dst_addr], &m_vram[src_addr], row_bytes);
    }
}

GP0State::Variant GPU::ProcessCPUToVRAMCopy(u32 word, VRAMCopyFields& fields) {
    for (int i = 0; i < 2; ++i) {
        const u16 halfword = word >> (16 * i);
        const size_t vram_x = (fields.vram_dest_x + fields.current_col) & 0x3FF;
        const size_t vram_y = (fields.vram_dest_y + fields.current_row) & 0x1FF;

        SetPixel(vram_x, vram_y, halfword);

        fields.halfwords_remaining--;
        fields.current_col++;

        if (fields.current_col == fields.copy_width) {
            fields.current_col = 0;
            fields.current_row++;

            if (fields.current_row == fields.copy_height) {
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
        const size_t vram_x = (fields.vram_dest_x + fields.current_col) & 0x3FF;
        const size_t vram_y = (fields.vram_dest_y + fields.current_row) & 0x1FF;

        const u16 halfword = GetPixel(vram_x, vram_y);
        word |= static_cast<u32>(halfword) << (16 * i);

        fields.halfwords_remaining--;
        fields.current_col++;

        if (fields.current_col == fields.copy_width) {
            fields.current_col = 0;
            fields.current_row++;

            if (fields.current_row == fields.copy_height) {
                fields.current_row = 0;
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
    const u16 color = RGB24To15(cmd.first_vertex_color);

    const u16 pos_x = (m_gp0_cmd[1] & 0xFFFF) & 0x3F0;
    const u16 pos_y = (m_gp0_cmd[1] >> 16) & 0x1FF;

    const u16 size_x = (((m_gp0_cmd[2] & 0xFFFF) & 0x3FF) + 0x0F) & ~0x0F;
    const u16 size_y = (m_gp0_cmd[2] >> 16) & 0x1FF;

    for (u32 y = pos_y; y < (pos_y + size_y); ++y) {
        for (u32 x = pos_x; x < (pos_x + size_x); ++x) {
            if ((0 <= x && x < VRAM_WIDTH) && (0 <= y && y < VRAM_HEIGHT)) {
                SetPixel(x, y, color);
            }
        }
    }
}

template <GPU::IsTransparent is_transparent>
void GPU::RenderRectangle(const RenderCommandBits& cmd) {
    const u32 pos_x = Common::SignExtend<11>(m_gp0_cmd[1]);
    const u32 pos_y = Common::SignExtend<11>(m_gp0_cmd[1] >> 16);

    u16 rect_width = 0;
    u16 rect_height = 0;

    switch (cmd.rect_size.Value()) {
    case RectangleSize::Variable:
        rect_width = m_gp0_cmd[2] & 0xFFFF;
        rect_height = m_gp0_cmd[2] >> 16;
        break;
    case RectangleSize::SinglePixel:
        rect_width = 1;
        rect_height = 1;
        break;
    case RectangleSize::Sprite8x8:
        rect_width = 8;
        rect_height = 8;
        break;
    case RectangleSize::Sprite16x16:
        rect_width = 16;
        rect_height = 16;
        break;
    }

    const u32 min_x = m_drawing_offset_x + pos_x;
    const u32 min_y = m_drawing_offset_y + pos_y;
    const u32 max_x = min_x + rect_width - 1;
    const u32 max_y = min_y + rect_height - 1;

    const u32 start_x = std::max<u32>(min_x, m_drawing_area_left);
    const u32 end_x = std::min<u32>(max_x, m_drawing_area_right);
    const u32 start_y = std::max<u32>(min_y, m_drawing_area_top);
    const u32 end_y = std::min<u32>(max_y, m_drawing_area_bottom);

    if (start_x > end_x || start_y > end_y) {
        return;
    }

    const u16 color = RGB24To15(cmd.first_vertex_color);

    for (u32 y = start_y; y <= end_y; ++y) {
        for (u32 x = start_x; x <= end_x; ++x) {
            RasterizePixel<is_transparent>(x, y, color);
        }
    }
}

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

template <GPU::IsTransparent is_transparent>
void GPU::RasterizePixel(u32 x, u32 y, u16 color) {
    u16 draw_color = color;

    if constexpr (is_transparent == IsTransparent::Yes) {
        const u16 back_color = GetPixel(x, y);
        draw_color = ApplySemiTransparency(back_color, color, m_stat.semi_transparency);
    }

    SetPixel(x, y, draw_color);
}

} // namespace Core::GPU
