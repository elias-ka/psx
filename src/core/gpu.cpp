#include "core/gpu.hpp"

#include <cstdlib>
#include <optional>
#include <utility>

#include "common/numeric.hpp"
#include "common/types.hpp"

namespace Core::GPU {

u32 GPU::ReadGPUSTAT() const noexcept {
    u32 gpustat{};

    gpustat |= static_cast<u32>(m_gpustat.texture_page_x_base) << 0;
    gpustat |= static_cast<u32>(m_gpustat.texture_page_y_base) << 4;
    gpustat |= static_cast<u32>(m_gpustat.semi_transparency.Value()) << 5;
    gpustat |= static_cast<u32>(m_gpustat.texture_color_depth.Value()) << 7;
    gpustat |= static_cast<u32>(m_gpustat.dither_enable) << 9;
    gpustat |= static_cast<u32>(m_gpustat.can_draw_to_display_area) << 10;
    gpustat |= static_cast<u32>(m_gpustat.set_mask_while_drawing) << 11;
    gpustat |= static_cast<u32>(m_gpustat.check_mask_before_drawing) << 12;
    gpustat |= static_cast<u32>(m_gpustat.interlace_field) << 13;
    gpustat |= static_cast<u32>(m_gpustat.texture_disable) << 15;
    gpustat |= static_cast<u32>(m_gpustat.horizontal_resolution_2) << 16;
    gpustat |= static_cast<u32>(m_gpustat.horizontal_resolution_1) << 17;
    gpustat |= static_cast<u32>(m_gpustat.vertical_resolution) << 19;
    gpustat |= static_cast<u32>(m_gpustat.video_mode.Value()) << 20;
    gpustat |= static_cast<u32>(m_gpustat.display_area_color_depth.Value()) << 21;
    gpustat |= static_cast<u32>(m_gpustat.vertical_interlace) << 22;
    gpustat |= static_cast<u32>(m_gpustat.display_disable) << 23;
    gpustat |= static_cast<u32>(m_gpustat.interrupt_request) << 24;

    gpustat |= 1 << 26; // Ready to receive command
    gpustat |= 1 << 27; // Ready to send VRAM to CPU
    gpustat |= 1 << 28; // Ready to receive DMA block

    gpustat |= static_cast<u32>(m_gpustat.dma_direction.Value()) << 29;

    gpustat |= 0 << 31;

    const auto dma_request = [&] -> u32 {
        switch (m_gpustat.dma_direction.Value()) {
        case DMADirection::Off:
            return 0;
        case DMADirection::FIFO:
            return 1;
        case DMADirection::CPUToGP0:
            return (gpustat >> 28) & 1;
        case DMADirection::CPUREADToCPU:
            return (gpustat >> 27) & 1;
        }
    }();
    gpustat |= dma_request << 25;

    return gpustat;
}

void GPU::WriteGP0(u32 word) noexcept {
    struct {
        // Requires a reference to GPU to access its private members
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
        GPU& gpu;
        u32 word;

        void operator()(const GP0State::WaitingForCmd& /*unused*/) const {
            switch (word >> 29) {
            case 1: {
                const auto cmd = Command::RenderPolygon{
                    .color = word & 0xFFFFFF,
                    .is_raw_texture = ((word >> 24) & 1) != 0,
                    .is_semi_transparent = ((word >> 25) & 1) != 0,
                    .is_textured = ((word >> 26) & 1) != 0,
                    .is_4_vertices = ((word >> 27) & 1) != 0,
                    .is_gouraud_shaded = ((word >> 28) & 1) != 0,
                };
                const int num_vertices = cmd.is_4_vertices ? 4 : 3;
                const int args_left =
                    (num_vertices * (1 + static_cast<int>(cmd.is_textured))) +
                    ((num_vertices - 1) * static_cast<int>(cmd.is_gouraud_shaded));
                gpu.StartWaitingForArgs(word, cmd, args_left);
                break;
            }
            case 2:
                spdlog::error("GPU: Unimplemented draw line");
                std::abort();
            case 3: {
                const auto cmd = Command::RenderRectangle{
                    .color = word & 0xFFFFFF,
                    .is_raw_texture = ((word >> 24) & 1) != 0,
                    .is_semi_transparent = ((word >> 25) & 1) != 0,
                    .is_textured = ((word >> 26) & 1) != 0,
                    .rect_size = (word >> 27) & 3,
                };
                const int args_left =
                    1 + static_cast<int>(cmd.is_textured) + static_cast<int>(cmd.rect_size == 0);
                gpu.StartWaitingForArgs(word, cmd, args_left);
                break;
            }
            case 4:
                gpu.StartWaitingForArgs(word, Command::VRAMToVRAMDMA{}, 3);
                break;
            case 5:
                gpu.StartWaitingForArgs(word, Command::CPUToVRAMDMA{}, 2);
                break;
            case 6:
                gpu.StartWaitingForArgs(word, Command::VRAMToCPUDMA{}, 2);
                break;
            case 0:
            case 7:
                switch (word >> 24) {
                case 0x00:
                    spdlog::debug("GPU: NOP");
                    gpu.m_gp0 = GP0State::WaitingForCmd{};
                    break;
                case 0x01:
                    gpu.m_gp0 = GP0State::WaitingForCmd{};
                    break;
                case 0x02:
                    spdlog::error("GPU: unimplemented quick fill command");
                    std::abort();
                    break;
                case 0x1F:
                    spdlog::debug("GPU: GP0 IRQ");
                    gpu.m_gpustat.interrupt_request = true;
                    gpu.m_gp0 = GP0State::WaitingForCmd{};
                    break;
                case 0xE1:
                    spdlog::debug("GPU: Set draw mode");
                    gpu.m_texture_page.bits = word;
                    gpu.m_gp0 = GP0State::WaitingForCmd{};
                    break;
                case 0xE2:
                    spdlog::debug("GPU: Set texture window");
                    gpu.m_texture_window.bits = word;
                    gpu.m_gp0 = GP0State::WaitingForCmd{};
                    break;
                case 0xE3:
                    gpu.m_drawing_area_x1 = word & 0x3FF;
                    gpu.m_drawing_area_y1 = (word >> 10) & 0x3FF;
                    spdlog::debug("GPU: Drawing area set to ({}, {}) - ({}, {})",
                                  gpu.m_drawing_area_x1, gpu.m_drawing_area_y1,
                                  gpu.m_drawing_area_x2, gpu.m_drawing_area_y2);
                    gpu.m_gp0 = GP0State::WaitingForCmd{};
                    break;
                case 0xE4:
                    gpu.m_drawing_area_x2 = word & 0x3FF;
                    gpu.m_drawing_area_y2 = (word >> 10) & 0x3FF;
                    spdlog::debug("GPU: Drawing area set to ({}, {}) - ({}, {})",
                                  gpu.m_drawing_area_x1, gpu.m_drawing_area_y1,
                                  gpu.m_drawing_area_x2, gpu.m_drawing_area_y2);
                    gpu.m_gp0 = GP0State::WaitingForCmd{};
                    break;
                case 0xE5:
                    gpu.m_drawing_area_x_offset = Common::SignExtend<11>(word & 0x7FF);
                    gpu.m_drawing_area_y_offset = Common::SignExtend<11>((word >> 11) & 0x7FF);
                    spdlog::debug("GPU: Drawing area offset set to ({}, {})",
                                  gpu.m_drawing_area_x_offset, gpu.m_drawing_area_y_offset);
                    gpu.m_gp0 = GP0State::WaitingForCmd{};
                    break;
                case 0xE6:
                    gpu.m_mask_bit.bits = word;
                    gpu.m_gp0 = GP0State::WaitingForCmd{};
                    break;
                default:
                    spdlog::error("GPU: Unimplemented GP0 command {:08x}", word);
                    std::abort();
                }
                break;
            default:
                spdlog::error("GPU: Unimplemented GP0 command {:08x}", word);
                std::abort();
            }
        }

        void operator()(const GP0State::WaitingForArgs& state) {
            const auto [cmd, arg_index, args_left] = state;

            gpu.m_gp0_args.at(arg_index) = word;
            spdlog::debug("GPU: GP0 write {:08x}, args left {}", word, args_left);

            if (args_left == 1) {
                gpu.m_gp0 = gpu.ExecuteCommand(cmd);
            } else {
                gpu.m_gp0 = GP0State::WaitingForArgs{
                    .cmd = cmd,
                    .arg_index = arg_index + 1,
                    .args_left = args_left - 1,
                };
            }
        }

        void operator()(GP0State::ReceivingData& state) const {
            gpu.m_gp0 = gpu.ProcessCPUToVRAMDMA(word, state.fields);
        }

        void operator()(const GP0State::SendingData& /*unused*/) const {
            spdlog::warn("GPU: Tried to write {:08x} to GP0 during VRAM to CPU blit", word);
            gpu.m_gp0 = GP0State::WaitingForCmd{};
        }
    } visitor{.gpu = *this, .word = word};

    std::visit(visitor, m_gp0);
}

void GPU::WriteGP1(u32 word) noexcept {
    switch (word >> 24) {
    case 0x00:
        spdlog::debug("GPU: Soft reset");
        m_gp0 = GP0State::WaitingForCmd{};
        m_gpustat.interrupt_request = false;
        m_gpustat.display_disable = true;
        m_gpustat.dma_direction = DMADirection::Off;
        m_display_vram_start_x = 0;
        m_display_vram_start_y = 0;
        m_display_range_x1 = 0x200;
        m_display_range_x2 = 0x200 + 256 * 10;
        m_display_range_y1 = 0x10;
        m_display_range_y2 = 0x10 + 240;
        m_gpustat.video_mode = VideoMode::NTSC;
        m_texture_page.bits = 0;
        m_texture_window.bits = 0;
        m_drawing_area_x1 = 0;
        m_drawing_area_y1 = 0;
        m_drawing_area_x2 = 0;
        m_drawing_area_y2 = 0;
        m_drawing_area_x_offset = 0;
        m_drawing_area_y_offset = 0;
        m_mask_bit.bits = 0;
        break;
    case 0x01:
        spdlog::debug("GPU: Reset command buffer");
        m_gp0 = GP0State::WaitingForCmd{};
        m_gp0_args.fill(0);
        break;
    case 0x02:
        spdlog::debug("GPU: ACK IRQ");
        m_gpustat.interrupt_request = false;
        break;
    case 0x03:
        m_gpustat.display_disable = ((word & 1) != 0U);
        spdlog::debug("GPU: Display {}", m_gpustat.display_disable ? "disabled" : "enabled");
        break;
    case 0x04:
        m_gpustat.dma_direction = static_cast<DMADirection>(word & 3);
        spdlog::debug("GPU: DMA direction set to {}",
                      std::to_underlying(m_gpustat.dma_direction.Value()));
        break;
    case 0x05:
        m_display_vram_start_x = word & 0x3FE;
        m_display_vram_start_y = (word >> 10) & 0x1FF;
        spdlog::debug("GPU: Display VRAM start set to ({}, {})", m_display_vram_start_x,
                      m_display_vram_start_y);
        break;
    case 0x06:
        m_display_range_x1 = word & 0xFFF;
        m_display_range_x2 = (word >> 12) & 0xFFF;
        spdlog::debug("GPU: Display range X set to ({}, {})", m_display_range_x1,
                      m_display_range_x2);
        break;
    case 0x07:
        m_display_range_y1 = word & 0x3FF;
        m_display_range_y2 = (word >> 10) & 0x3FF;
        spdlog::debug("GPU: Display range Y set to ({}, {})", m_display_range_y1,
                      m_display_range_y2);
        break;
    case 0x08:
        m_gpustat.horizontal_resolution_1 = word & 3;
        m_gpustat.horizontal_resolution_2 = (word >> 6) & 1;
        m_gpustat.vertical_resolution = (((word >> 2) & 1) != 0U);
        m_gpustat.video_mode = static_cast<VideoMode>((word >> 3) & 1);
        m_gpustat.display_area_color_depth = static_cast<DisplayAreaColorDepth>((word >> 4) & 1);
        m_gpustat.vertical_interlace = (((word >> 5) & 1) != 0U);
        m_gpustat.flip_screen_horizontally = (((word >> 7) & 1) != 0U);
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
    case 0x1F:
        switch (word & 7) {
        case 0x00:
        case 0x01:
        case 0x06:
        case 0x07:
            break;
        case 0x02:
            m_gpuread_latch = m_texture_window.bits;
            break;
        case 0x03:
            m_gpuread_latch = static_cast<u32>(m_drawing_area_x1 | (m_drawing_area_y1 << 10));
            break;
        case 0x04:
            m_gpuread_latch = static_cast<u32>(m_drawing_area_x2 | (m_drawing_area_y2 << 10));
            break;
        case 0x05:
            m_gpuread_latch =
                static_cast<u32>(m_drawing_area_x_offset | (m_drawing_area_y_offset << 11));
            break;
        default:
            break;
        }
        break;
    default:
        spdlog::error("GPU: Unimplemented GP1 command {:08x}", word);
        std::abort();
    }
}

void GPU::StartWaitingForArgs(u32 cmd_word, Command::Variant cmd, int args_after_cmd) noexcept {
    m_gp0_args.fill(0xDEADBEEF);
    m_gp0_args[0] = cmd_word;

    if (args_after_cmd <= 0) {
        m_gp0 = ExecuteCommand(cmd);
        return;
    }

    m_gp0 = GP0State::WaitingForArgs{.cmd = cmd, .arg_index = 1, .args_left = args_after_cmd};
}

VRAMCopyFields GPU::InitializeDMA() const noexcept {
    u16 width = m_gp0_args[1] & 0x3FF;
    if (width == 0) {
        width = 1024;
    }

    u16 height = (m_gp0_args[1] >> 16) & 0x1FF;
    if (height == 0) {
        height = 512;
    }

    return VRAMCopyFields{
        .vram_x = static_cast<u16>(m_gp0_args[0] & 0x3FF),
        .vram_y = static_cast<u16>((m_gp0_args[0] >> 16) & 0x1FF),
        .width = width,
        .height = height,
        .curr_x = 0,
        .curr_y = 0,
        .halfwords_remaining = (width * height + 1) / 2,
    };
}

GP0State::Variant GPU::ExecuteCommand(Command::Variant cmd) noexcept {
    struct {
        // Requires a reference to GPU to access its private members
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
        GPU& gpu;

        GP0State::Variant operator()(const Command::RenderPolygon& /*unused*/) {
            spdlog::error("GPU: Unimplemented draw polygon command");
            std::abort();
        }

        GP0State::Variant operator()(const Command::RenderLine& /*unused*/) {
            spdlog::error("GPU: Unimplemented draw line command");
            std::abort();
        }

        GP0State::Variant operator()(const Command::RenderRectangle& /*unused*/) {
            spdlog::error("GPU: Unimplemented draw rectangle command");
            std::abort();
        }

        GP0State::Variant operator()(const Command::VRAMToVRAMDMA& /*unused*/) {
            spdlog::error("GPU: Unimplemented VRAM to VRAM blit command");
            std::abort();
        }

        GP0State::Variant operator()(const Command::CPUToVRAMDMA& /*unused*/) const {
            spdlog::debug("GPU: Execute CPU to VRAM DMA");
            const auto fields = gpu.InitializeDMA();
            return GP0State::ReceivingData{fields};
        }

        GP0State::Variant operator()(const Command::VRAMToCPUDMA& /*unused*/) const {
            spdlog::debug("GPU: Execute VRAM to CPU DMA");
            auto fields = gpu.InitializeDMA();
            return GP0State::SendingData{fields};
        }
    } visitor{.gpu = *this};

    return std::visit(visitor, cmd);
}

GP0State::Variant GPU::ProcessCPUToVRAMDMA(u32 value, VRAMCopyFields& fields) noexcept {
    for (int i = 0; i < 2; ++i) {
        const u16 halfword = static_cast<u16>(value >> (i * 16));
        const u16 x = (fields.vram_x + fields.curr_x) % 1024;
        const u16 y = (fields.vram_y + fields.curr_y) % 512;

        m_vram[(y * 1024) + x] = halfword;
        fields.halfwords_remaining--;

        if (++fields.curr_x == fields.width) {
            fields.curr_x = 0;

            if (++fields.curr_y == fields.height) {
                break;
            }
        }
    }

    if (fields.halfwords_remaining == 0) {
        return GP0State::WaitingForCmd{};
    }

    return GP0State::ReceivingData{fields};
}

u32 GPU::ProcessVRAMToCPUDMA(VRAMCopyFields& fields) noexcept {
    u32 word{};

    for (int i = 0; i < 2; ++i) {
        const u16 x = (fields.vram_x + fields.curr_x) % 1024;
        const u16 y = (fields.vram_y + fields.curr_y) % 512;

        const u16 vram_value = m_vram[(y * 1024) + x];
        word |= static_cast<u32>(vram_value) << (i * 16);
        fields.halfwords_remaining--;

        if (++fields.curr_x == fields.width) {
            fields.curr_x = 0;

            if (++fields.curr_y == fields.height) {
                break;
            }
        }
    }

    if (fields.halfwords_remaining == 0) {
        m_gp0 = GP0State::WaitingForCmd{};
    } else {
        m_gp0 = GP0State::SendingData{fields};
    }

    return word;
}

u32 GPU::ReadRegister(u32 offset) noexcept {
    if (offset == 0) {
        spdlog::debug("GPU: ReadRegister GPUREAD");
        if (auto* state = std::get_if<GP0State::SendingData>(&m_gp0); state) {
            m_gpuread = ProcessVRAMToCPUDMA(state->fields);
        } else if (m_gpuread_latch.has_value()) {
            m_gpuread = *std::exchange(m_gpuread_latch, std::nullopt);
        }
        return m_gpuread;
    }

    if (offset == 4) {
        spdlog::debug("GPU: ReadRegister GPUSTAT");
        return ReadGPUSTAT();
    }

    spdlog::error("GPU: Invalid register read at offset {:08x}", offset);
    std::abort();
}

void GPU::WriteRegister(u32 offset, u32 value) noexcept {
    if (offset == 0) {
        WriteGP0(value);
    } else if (offset == 4) {
        WriteGP1(value);
    } else {
        spdlog::error("GPU: Invalid register write at offset {:08x}", offset);
        std::abort();
    }
}

} // namespace Core::GPU
