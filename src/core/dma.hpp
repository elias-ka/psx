#pragma once

#include <dolphin/BitField.h>

#include <span>

#include "common/types.hpp"
#include "core/gpu/gpu.hpp"

namespace Core::Dma {

enum : u32 {
    CHANNEL_COUNT = 7,
};

enum class Port : u32 {
    MdecIn = 0,
    MdecOut = 1,
    Gpu = 2,
    Cdrom = 3,
    Spu = 4,
    Pio = 5,
    Otc = 6,
};

union ControlRegister {
    u32 bits{};

    BitField<0, 3, u32> mdecin_priority;
    BitField<3, 1, bool, u32> mdecin_master_enable;
    BitField<4, 3, u32> mdecout_priority;
    BitField<7, 1, bool, u32> mdecout_master_enable;
    BitField<8, 3, u32> gpu_priority;
    BitField<11, 1, bool, u32> gpu_master_enable;
    BitField<12, 3, u32> cdrom_priority;
    BitField<15, 1, bool, u32> cdrom_master_enable;
    BitField<16, 3, u32> spu_priority;
    BitField<19, 1, bool, u32> spu_master_enable;
    BitField<20, 3, u32> pio_priority;
    BitField<23, 1, bool, u32> pio_master_enable;
    BitField<24, 3, u32> otc_priority;
    BitField<27, 1, bool, u32> otc_master_enable;
    BitField<28, 3, u32> cpu_memory_access_priority;
};

union InterruptRegister {
    u32 bits{};

    BitField<15, 1, bool, u32> bus_error;
    BitField<16, 1, bool, u32> mdecin_irq_enable;
    BitField<17, 1, bool, u32> mdecout_irq_enable;
    BitField<18, 1, bool, u32> gpu_irq_enable;
    BitField<19, 1, bool, u32> cdrom_irq_enable;
    BitField<20, 1, bool, u32> spu_irq_enable;
    BitField<21, 1, bool, u32> pio_irq_enable;
    BitField<22, 1, bool, u32> otc_irq_enable;
    BitField<23, 1, bool, u32> master_irq_enable;
    BitField<24, 1, bool, u32> mdecin_irq_flag;
    BitField<25, 1, bool, u32> mdecout_irq_flag;
    BitField<26, 1, bool, u32> gpu_irq_flag;
    BitField<27, 1, bool, u32> cdrom_irq_flag;
    BitField<28, 1, bool, u32> spu_irq_flag;
    BitField<29, 1, bool, u32> pio_irq_flag;
    BitField<30, 1, bool, u32> otc_irq_flag;
    BitField<31, 1, bool, u32> master_irq_flag;

    [[nodiscard]] bool IsInterruptPending() const {
        const u8 channel_irq_enable = (bits >> 16) & 0x7F;
        const u8 channel_irq_pending = (bits >> 24) & 0x7F;
        const bool any_channel_pending = (channel_irq_enable & channel_irq_pending) != 0;
        return bus_error || (master_irq_enable && any_channel_pending);
    }
};

enum class SyncMode : u32 {
    Manual = 0,
    Request = 1,
    LinkedList = 2,
    Reserved = 3,
};

enum class TransferDirection : u32 {
    ToRam = 0,
    FromRam = 1,
};

union ChannelControlRegister {
    u32 bits{};

    BitField<0, 1, TransferDirection, u32> transfer_direction;
    BitField<1, 1, bool, u32> madr_step_backward;
    BitField<8, 1, bool, u32> chopping_enable;
    BitField<9, 2, SyncMode, u32> sync_mode;
    BitField<16, 3, u32> chopping_dma_window_size; // 1 << N words
    BitField<20, 3, u32> chopping_cpu_window_size; // 1 << N cycles
    BitField<24, 1, bool, u32> started_or_busy;
    BitField<28, 1, bool, u32> force_start;
};

union BlockControlRegister {
    u32 bits{};

    union {
        BitField<0, 16, u32> word_count;

        [[nodiscard]] u32 WordCount() const {
            return (word_count == 0) ? 0x10000 : word_count.Value();
        }
    } manual;

    union {
        BitField<0, 16, u32> block_size;
        BitField<16, 16, u32> block_count;

        [[nodiscard]] u32 BlockSize() const {
            return (block_size == 0) ? 0x10000 : block_size.Value();
        }

        [[nodiscard]] u32 BlockCount() const {
            return (block_count == 0) ? 0x10000 : block_count.Value();
        }
    } request;
};

struct Channel {
    u32 base_address{};
    ChannelControlRegister channel_control{};
    BlockControlRegister block_control{};

    [[nodiscard]] bool IsActive() const {
        return channel_control.started_or_busy &&
               (channel_control.sync_mode == SyncMode::Manual ? channel_control.force_start.Value()
                                                              : true);
    }

    void EndTransfer() {
        channel_control.started_or_busy = false;
        channel_control.force_start = false;
    }
};

struct DmaControl {
    std::array<Channel, CHANNEL_COUNT> channels{};
    ControlRegister dpcr{0x07654321};
    InterruptRegister dicr{};
};

template <Port DstPort>
void Transfer(DmaControl& dma, Gpu::Gpu& gpu, std::span<u8> ram);

using TransferFn = void (*)(DmaControl&, Gpu::Gpu&, std::span<u8>);
inline constexpr std::array<TransferFn, CHANNEL_COUNT> CHANNEL_HANDLERS = {{
    &Transfer<Port::MdecIn>,
    &Transfer<Port::MdecOut>,
    &Transfer<Port::Gpu>,
    &Transfer<Port::Cdrom>,
    &Transfer<Port::Spu>,
    &Transfer<Port::Pio>,
    &Transfer<Port::Otc>,
}};

} // namespace Core::Dma
