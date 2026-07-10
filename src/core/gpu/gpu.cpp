#include "core/gpu/gpu.hpp"

#include <algorithm>
#include <cstring>

#include "common/bit_ops.hpp"
#include "common/types.hpp"
#include "common/variant_helper.hpp"
#include "core/gpu/color.hpp"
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
    ret.ready_to_recv_cmd = true;
    ret.ready_to_recv_dma = true;
    ret.ready_to_send_vram = true;
    ret.vert_res = VerticalResolution::Single;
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
            .args_remaining = 1 + static_cast<u32>(bits.rect_size == RectangleSize::Variable) +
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
        RenderRectangle(cmd_bits);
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

static Vec2<u16> UnpackCoord(u32 word) {
    const u16 x = word & 0x3FF;
    const u16 y = (word >> 16) & 0x1FF;
    return {.x = x, .y = y};
};

VramCopyFields Gpu::InitializeDma() {
    const Vec2<u16> vram_dest = UnpackCoord(m_command_fifo.Pop());

    Vec2<u16> copy_size = UnpackCoord(m_command_fifo.Pop());
    if (copy_size.x == 0) {
        copy_size.x = 1024;
    }
    if (copy_size.y == 0) {
        copy_size.y = 512;
    }

    return VramCopyFields{
        .vram_dest = vram_dest,
        .copy_size = copy_size,
        .curr_pos = {.x = 0, .y = 0},
        .rem_halfwords = static_cast<u32>(((copy_size.x * copy_size.y) + 1) & ~1),
    };
}

void Gpu::ProcessVramToVramCopy() {
    const Vec2<u16> src = UnpackCoord(m_command_fifo.Pop());
    const Vec2<u16> dst = UnpackCoord(m_command_fifo.Pop());

    Vec2<u16> size = UnpackCoord(m_command_fifo.Pop());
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
        const auto halfword = static_cast<u16>(word >> (16 * i));
        const u32 vram_x = (fields.vram_dest.x + fields.curr_pos.x) & 0x3FF;
        const u32 vram_y = (fields.vram_dest.y + fields.curr_pos.y) & 0x1FF;

        SetPixel(vram_x, vram_y, halfword);

        fields.rem_halfwords--;

        if (++fields.curr_pos.x == fields.copy_size.x) {
            fields.curr_pos.x = 0;

            if (++fields.curr_pos.y == fields.copy_size.y) {
                return Gp0State::WaitingForCommand{};
            }
        }
    }

    if (fields.rem_halfwords == 0) {
        return Gp0State::WaitingForCommand{};
    }

    return Gp0State::ReceivingData{fields};
}

u32 Gpu::ProcessVramToCpuCopy(VramCopyFields& fields) {
    u32 word{};

    for (int i = 0; i < 2; ++i) {
        const u32 vram_x = (fields.vram_dest.x + fields.curr_pos.x) & 0x3FF;
        const u32 vram_y = (fields.vram_dest.y + fields.curr_pos.y) & 0x1FF;

        const u16 halfword = GetPixel(vram_x, vram_y);
        word |= static_cast<u32>(halfword) << (16 * i);

        fields.rem_halfwords--;

        if (++fields.curr_pos.x == fields.copy_size.x) {
            fields.curr_pos.x = 0;

            if (++fields.curr_pos.y == fields.copy_size.y) {
                fields.curr_pos.y = 0;
                break;
            }
        }
    }

    if (fields.rem_halfwords == 0) {
        m_gp0_state = Gp0State::WaitingForCommand{};
    } else {
        m_gp0_state = Gp0State::SendingData(fields);
    }

    return word;
}

void Gpu::QuickFill(const RenderCommandBits& cmd) {
    const u32 pos_word = m_command_fifo.Pop();
    const Vec2<u32> pos = {
        .x = (pos_word & 0xFFFF) & 0x3F0,
        .y = (pos_word >> 16) & 0x1FF,
    };

    const u32 size_word = m_command_fifo.Pop();
    const Vec2<u32> size = {
        .x = (((size_word & 0xFFFF) & 0x3FF) + 0x0F) & ~0x0FU,
        .y = (size_word >> 16) & 0x1FF,
    };

    const auto color = PsxColor(cmd.first_vertex_color);

    for (u32 y = pos.y; y < (pos.y + size.y); ++y) {
        for (u32 x = pos.x; x < (pos.x + size.x); ++x) {
            if (x < VRAM_WIDTH && y < VRAM_HEIGHT) {
                SetPixel(x, y, static_cast<u16>(color));
            }
        }
    }
}

static std::pair<Vec2<u32>, Vec2<u32>> UnpackClutIndexAndUv(u32 word) {
    const Vec2<u32> clut_index = {
        .x = (((word >> 16)) & 0x3F) << 4,
        .y = (word >> 16),
    };
    const Vec2<u32> uv = {
        .x = word & 0xFF,
        .y = (word >> 8) & 0xFF,
    };
    return {clut_index, uv};
};

void Gpu::RenderRectangle(const RenderCommandBits& cmd) {
    const u32 pos_word = m_command_fifo.Pop();

    Vec2<s32> pos = {
        .x = Common::SignExtend<11>(pos_word),
        .y = Common::SignExtend<11>(pos_word >> 16),
    };

    if ((pos.x <= -1024 || pos.x >= 1024) || (pos.y <= -512 || pos.y >= 512)) {
        return;
    }

    const auto [size_x, size_y] = [&] -> std::pair<s32, s32> {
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

    pos.x += m_draw_offs.x;
    pos.y += m_draw_offs.y;

    const s32 end_x = std::clamp(pos.x + size_x, -1024, 1024);
    const s32 end_y = std::clamp(pos.y + size_y, -1024, 1024);

    Vec2<u32> clut;
    Vec2<u32> uv;
    if (cmd.is_textured) {
        std::tie(clut, uv) = UnpackClutIndexAndUv(m_command_fifo.Pop());
    }

    for (s32 y = std::max(pos.y, 0); y <= end_y; ++y) {
        for (s32 x = std::max(pos.x, 0); x <= end_x; ++x) {
            RasterizePixel(static_cast<u32>(x), static_cast<u32>(y), cmd.first_vertex_color, clut,
                           uv, cmd.is_textured, cmd.texture_mode == TextureMode::Raw,
                           cmd.is_semi_transparent);
        }
    }
}

u16 Gpu::GetPixel(u32 x, u32 y) const { return m_vram[(y * VRAM_WIDTH) + x]; }

void Gpu::SetPixel(u32 x, u32 y, u16 color) { m_vram[(y * VRAM_WIDTH) + x] = color; }

u16 Gpu::GetTexel(Vec2<u32> texcoord, Vec2<u32> clut, TextureColorDepth depth) const {
    auto apply_window = [&](u32 coord, u32 mask, u32 offset) -> u32 {
        return ((coord & ~(mask * 8)) | ((offset & mask) * 8)) & 0xFF;
    };
    texcoord.x = apply_window(texcoord.x, m_tex_window_mask.x, m_tex_window_offs.x);
    texcoord.y = apply_window(texcoord.y, m_tex_window_mask.y, m_tex_window_offs.y);

    const u32 base_x = m_stat.TexturePageBaseX();
    const u32 base_y = m_stat.TexturePageBaseY();

    switch (depth) {
    case TextureColorDepth::Bits4: {
        spdlog::debug("4 bit tex");
        const u16 texel = GetPixel(base_x + (texcoord.x / 4), base_y + texcoord.y);
        const u32 clut_index = (texel >> ((texcoord.x % 4) * 4)) & 0xF;
        return GetPixel(clut.x + clut_index, clut.y);
    }
    case TextureColorDepth::Bits8: {
        spdlog::debug("8 bit tex");
        const u16 texel = GetPixel(base_x + (texcoord.x / 2), base_y + texcoord.y);
        const u32 clut_index = (texel >> ((texcoord.x % 2) * 8)) & 0xFF;
        return GetPixel(clut.x + clut_index, clut.y);
    }
    case TextureColorDepth::Bits15:
    case TextureColorDepth::Reserved: {
        return GetPixel(base_x + texcoord.x, base_y + texcoord.y);
    }
    }
}

static Rgba ApplySemiTransparency(Rgba back, Rgba front, SemiTransparency transparency) {
    Rgba out;
    switch (transparency) {
    case SemiTransparency::HalfBackPlusHalfFront:
        out.r = std::min<u8>((back.r + front.r) / 2, 0xFF);
        out.g = std::min<u8>((back.g + front.g) / 2, 0xFF);
        out.b = std::min<u8>((back.b + front.b) / 2, 0xFF);
        break;
    case SemiTransparency::BackPlusFront:
        out.r = std::min<u8>(back.r + front.r, 0xFF);
        out.g = std::min<u8>(back.g + front.g, 0xFF);
        out.b = std::min<u8>(back.b + front.b, 0xFF);
        break;
    case SemiTransparency::BackMinusFront:
        out.r = std::max<u8>(back.r - front.r, 0);
        out.g = std::max<u8>(back.g - front.g, 0);
        out.b = std::max<u8>(back.b - front.b, 0);
        break;
    case SemiTransparency::BackPlusQuarterFront:
        out.r = std::min<u8>(back.r + (front.r / 4), 0xFF);
        out.g = std::min<u8>(back.g + (front.g / 4), 0xFF);
        out.b = std::min<u8>(back.b + (front.b / 4), 0xFF);
        break;
    }
    return out;
}

void Gpu::RasterizePixel(u32 x, u32 y, Rgba color, Vec2<u32> clut, Vec2<u32> texcoord,
                         bool is_textured, bool is_raw_texture, bool is_transparent) {
    auto draw_color = PsxColor(color);

    if (is_textured) {
        const u16 texel = GetTexel(texcoord, clut, m_stat.tex_depth);
        if (texel == 0) {
            return;
        }

        if (is_raw_texture) {
            draw_color.bits = texel;
        } else {
            // dither
        }
    }

    if (is_transparent) {
        const auto back_color = Rgba(GetPixel(x, y));
        const auto transparent_color = PsxColor(
            ApplySemiTransparency(back_color, draw_color.ToRgb(), m_stat.semi_transparency));
        draw_color.bits = transparent_color.bits;
    }

    if (m_stat.check_mask_before_drawing) {
        if (draw_color.mask) {
            return;
        }
    }

    if (m_stat.set_mask_while_drawing) {
        draw_color.mask = true;
    }

    SetPixel(x, y, draw_color.bits);
}

void Gpu::SetDrawMode(u32 word) {
    m_stat.texpage_x_base = word & 0xF;
    m_stat.texpage_y_base = (word >> 4) & 1;
    m_stat.semi_transparency = static_cast<SemiTransparency>((word >> 5) & 3);
    m_stat.tex_depth = static_cast<TextureColorDepth>((word >> 7) & 3);
    m_stat.dither_enable = ((word >> 9) & 1) != 0;
    m_stat.can_draw_to_display_area = ((word >> 10) & 1) != 0;
    m_stat.tex_disable = ((word >> 11) & 1) != 0;
}

void Gpu::SetTextureWindow(u32 word) {
    m_tex_window_mask.x = word & 0x1F;
    m_tex_window_mask.y = (word >> 5) & 0x1F;
    m_tex_window_offs.x = (word >> 10) & 0x1F;
    m_tex_window_offs.y = (word >> 15) & 0x1F;
}

void Gpu::SetDrawingAreaStart(u32 word) {
    m_draw_area_start.x = word & 0x3FF;
    m_draw_area_start.y = (word >> 10) & 0x3FF;
}

void Gpu::SetDrawingAreaEnd(u32 word) {
    m_draw_area_end.x = word & 0x3FF;
    m_draw_area_end.y = (word >> 10) & 0x3FF;
}

void Gpu::SetDrawingOffset(u32 word) {
    m_draw_offs.x = Common::SignExtend<11>(word & 0x7FF);
    m_draw_offs.y = Common::SignExtend<11>((word >> 11) & 0x7FF);
}

void Gpu::SetMaskBit(u32 word) {
    m_stat.set_mask_while_drawing = (word & 1) != 0;
    m_stat.check_mask_before_drawing = (word & 2) != 0;
}

void Gpu::SoftReset() {
    m_gp0_state = Gp0State::WaitingForCommand{};
    m_stat.bits = 0;
    m_tex_window_mask = {.x = 0, .y = 0};
    m_tex_window_offs = {.x = 0, .y = 0};
    m_draw_area_start = {.x = 0, .y = 0};
    m_draw_area_end = {.x = 0, .y = 0};
    m_draw_offs = {.x = 0, .y = 0};
    m_disp_vram_start = {.x = 0, .y = 0};
    m_disp_start = {.x = 0x200, .y = 0x10};
    m_disp_end = {.x = 0xC00, .y = 0x100};
}

void Gpu::ResetCommandBuffer() { m_gp0_state = Gp0State::WaitingForCommand{}; }

void Gpu::AcknowledgeInterrupt() { m_stat.int_request = false; }

void Gpu::SetDisplayEnable(u32 word) { m_stat.display_disable = (word & 1) != 0; }

void Gpu::SetDmaDirection(u32 word) { m_stat.dma_direction = static_cast<DmaDirection>(word & 3); }

void Gpu::SetDisplayVramStart(u32 word) {
    m_disp_vram_start.x = word & 0x3FE;
    m_disp_vram_start.y = (word >> 10) & 0x1FF;
}

void Gpu::SetDisplayRangeHorizontal(u32 word) {
    m_disp_start.x = word & 0xFFF;
    m_disp_end.x = (word >> 12) & 0xFFF;
}

void Gpu::SetDisplayRangeVertical(u32 word) {
    m_disp_start.y = word & 0x3FF;
    m_disp_end.y = (word >> 10) & 0x3FF;
}

void Gpu::SetDisplayMode(u32 word) {
    m_stat.horiz_res1 = word & 3;
    m_stat.horiz_res2 = (word >> 6) & 1;
    m_stat.vert_res = static_cast<VerticalResolution>(((word >> 2) & 1) != 0);
    m_stat.video_mode = static_cast<VideoMode>(((word >> 3) & 1) != 0);
    m_stat.disp_area_depth = static_cast<DisplayAreaColorDepth>(((word >> 4) & 1) != 0);
    m_stat.vert_interlace = ((word >> 5) & 1) != 0;
    if (((word >> 7) & 1) != 0) {
        spdlog::error("GPU: Unsupported display mode");
        std::abort();
    }
}

void Gpu::ReadInternalRegister(u8 reg_index) {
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
}

} // namespace Core::Gpu
