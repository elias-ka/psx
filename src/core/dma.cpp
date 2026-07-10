#include "core/dma.hpp"

#include <spdlog/spdlog.h>

#include <cstdlib>
#include <span>
#include <utility>

#include "common/mem_access.hpp"
#include "common/types.hpp"
#include "core/gpu/gpu.hpp"

namespace Core::Dma {

static constexpr u32 END_OF_LIST_MARKER = 0x00FFFFFF;
static constexpr u32 RAM_ADDR_MASK = 0x1FFFFC;

template <Port DstPort>
void Transfer(DmaControl& dma, Gpu::Gpu& gpu, std::span<u8> ram) {
    Channel& c = dma.channels[std::to_underlying(DstPort)];
    c.channel_control.force_start = false;

    switch (c.channel_control.sync_mode) {
    case SyncMode::Manual:
    case SyncMode::Request: {
        const u32 increment = c.channel_control.madr_step_backward ? static_cast<u32>(-4) : 4;

        u32 transfer_size{};
        if (c.channel_control.sync_mode == SyncMode::Manual) {
            transfer_size = c.block_control.manual.WordCount();
        } else {
            const u32 block_count = c.block_control.request.BlockCount();
            const u32 block_size = c.block_control.request.BlockSize();
            transfer_size = block_count * block_size;
        }

        u32 addr = c.base_address;

        while (transfer_size > 0) {
            u32 cur_addr = addr & RAM_ADDR_MASK;

            if (c.channel_control.transfer_direction == TransferDirection::FromRam) {
                const u32 src_word = Common::Load<u32>(&ram[cur_addr]);

                if constexpr (DstPort == Port::Gpu) {
                    gpu.WriteGp0(src_word);
                } else {
                    spdlog::error("Unhandled DMA ram to device transfer on port {}",
                                  std::to_underlying(DstPort));
                    std::abort();
                }
            } else {
                u32 src_word{};
                if constexpr (DstPort == Port::Otc) {
                    src_word = (transfer_size == 1) ? END_OF_LIST_MARKER : ((addr - 4) & 0x1FFFFF);
                } else {
                    spdlog::error("Unhandled DMA source port {}", std::to_underlying(DstPort));
                    std::abort();
                }
                Common::Store(&ram[cur_addr], src_word);
            }

            addr += increment;
            transfer_size--;
        }

        c.EndTransfer();
        break;
    }
    case SyncMode::LinkedList: {
        if (c.channel_control.transfer_direction == TransferDirection::ToRam) {
            spdlog::error("Invalid DMA direction for linked list mode");
            std::abort();
        }

        if constexpr (DstPort != Port::Gpu) {
            spdlog::error("Attempted linked list DMA transfer on port {}",
                          std::to_underlying(DstPort));
            std::abort();
        }

        u32 addr = c.base_address & RAM_ADDR_MASK;

        for (;;) {
            const u32 header = Common::Load<u32>(&ram[addr]);

            for (u32 transfer_size = header >> 24; transfer_size; --transfer_size) {
                addr = (addr + 4) & RAM_ADDR_MASK;
                const u32 command = Common::Load<u32>(&ram[addr]);
                gpu.WriteGp0(command);
            }

            if ((header & 0x800000) != 0) {
                break;
            }

            addr = header & RAM_ADDR_MASK;
        }

        c.EndTransfer();
        break;
    }
    default: {
        spdlog::critical("DMA: Attempted transfer when channel sync_mode is SyncMode::Reserved");
        std::abort();
    }
    }
}

template void Transfer<Port::MdecIn>(DmaControl&, Gpu::Gpu&, std::span<u8>);
template void Transfer<Port::MdecOut>(DmaControl&, Gpu::Gpu&, std::span<u8>);
template void Transfer<Port::Gpu>(DmaControl&, Gpu::Gpu&, std::span<u8>);
template void Transfer<Port::Cdrom>(DmaControl&, Gpu::Gpu&, std::span<u8>);
template void Transfer<Port::Spu>(DmaControl&, Gpu::Gpu&, std::span<u8>);
template void Transfer<Port::Pio>(DmaControl&, Gpu::Gpu&, std::span<u8>);
template void Transfer<Port::Otc>(DmaControl&, Gpu::Gpu&, std::span<u8>);

} // namespace Core::Dma
