#include "core/dma.hpp"

#include <spdlog/spdlog.h>
#include <utility>

namespace {
constexpr u32 END_OF_LIST_MARKER = 0x00FFFFFF;
} // namespace

namespace Core::DMA {

// FIXME: the reinterpret_casts are nasty

template <Port port>
void Transfer(DMAControl& dma, std::span<u8> ram) {
    Channel& chan = dma.channels[std::to_underlying(port)];
    chan.channel_control.force_start = false;

    switch (chan.channel_control.sync_mode) {
    case SyncMode::Manual:
    case SyncMode::Request: {
        const u32 increment = chan.channel_control.madr_step_backward ? static_cast<u32>(-4) : 4;

        u32 transfer_size = [&chan] {
            if (chan.channel_control.sync_mode == SyncMode::Manual) {
                return chan.block_control.manual.GetWordCount();
            }
            const u32 block_count = chan.block_control.request.GetBlockCount();
            const u32 block_size = chan.block_control.request.GetBlockSize();
            return block_count * block_size;
        }();

        u32 addr = chan.base_address & 0x1FFFFC;

        while (transfer_size > 0) {
            if (addr + 4 > ram.size()) {
                spdlog::error("DMA transfer out of bounds");
                std::abort();
            }

            if (chan.channel_control.transfer_direction == TransferDirection::FromRAM) {
                u32 src_word = *reinterpret_cast<const u32*>(&ram[addr]);
                if constexpr (port == Port::GPU) {
                    spdlog::debug("DMA GPU data {:08x}", src_word);
                } else {
                    spdlog::error("Unhandled DMA ram to device transfer on port {}",
                                  std::to_underlying(port));
                    std::abort();
                }
            } else {
                u32 src_word{};
                if constexpr (port == Port::OTC) {
                    src_word = (transfer_size == 1) ? END_OF_LIST_MARKER : ((addr - 4) & 0x1FFFFF);
                } else {
                    spdlog::error("Unhandled DMA source port {}", std::to_underlying(port));
                    std::abort();
                }
                *reinterpret_cast<u32*>(&ram[addr]) = src_word;
            }

            addr += increment;
            transfer_size--;
        }

        chan.EndTransfer();
        break;
    }
    case SyncMode::LinkedList: {
        if (chan.channel_control.transfer_direction == TransferDirection::ToRAM) {
            spdlog::error("Invalid DMA direction for linked list mode");
            std::abort();
        }

        if constexpr (port != Port::GPU) {
            spdlog::error("Attempted linked list DMA transfer on port {}",
                          std::to_underlying(port));
            std::abort();
        }

        u32 addr = chan.base_address & 0x1FFFFC;

        while (true) {
            const u32 header = *reinterpret_cast<const u32*>(&ram[addr]);

            for (u32 transfer_size = header >> 24; transfer_size > 0; --transfer_size) {
                addr = (addr + 4) & 0x1FFFFC;
                const u32 command = *reinterpret_cast<const u32*>(&ram[addr]);
                spdlog::debug("GPU command {:08x}", command);
            }

            if ((header & 0x800000) != 0) {
                break;
            }

            addr = header & 0x1FFFFC;
        }

        chan.EndTransfer();
        break;
    }
    default: {
        spdlog::critical("DMA: Attempted transfer when channel sync_mode is SyncMode::Reserved");
        std::abort();
    }
    }
}

template void Transfer<Port::MDECin>(DMAControl&, std::span<u8>);
template void Transfer<Port::MDECout>(DMAControl&, std::span<u8>);
template void Transfer<Port::GPU>(DMAControl&, std::span<u8>);
template void Transfer<Port::CDROM>(DMAControl&, std::span<u8>);
template void Transfer<Port::SPU>(DMAControl&, std::span<u8>);
template void Transfer<Port::PIO>(DMAControl&, std::span<u8>);
template void Transfer<Port::OTC>(DMAControl&, std::span<u8>);

} // namespace Core::DMA
