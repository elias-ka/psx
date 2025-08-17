#include "core/system.hpp"

#include <spdlog/spdlog.h>

#include "common/types.hpp"
#include "core/bios.hpp"
#include "core/dma.hpp"
#include "core/mips/interpreter.hpp"

namespace Core {

namespace {
constexpr std::array<u32, 8> REGION_MASKS = {
    0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, // KUSEG: 2048M
    0x7FFFFFFF,                                     // KSEG0: 512M
    0x1FFFFFFF,                                     // KSEG1: 512M
    0xFFFFFFFF, 0xFFFFFFFF                          // KSEG2: 1024M
};
} // namespace

struct System::Impl {
    MIPS::Interpreter cpu;
    DMA::DMAControl dma;
    BIOS::Image bios;
    std::array<u8, RAM_SIZE> ram{};

    explicit Impl(System* system, BIOS::Image bios) : cpu{system}, bios{std::move(bios)} {}

    u32 ReadDMARegister(u32 offset) const {
        const u32 major = (offset & 0x70) >> 4;
        const u32 minor = offset & 0xF;

        switch (major) {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
        case 6: {
            const DMA::Channel& channel = dma.channels[major];
            switch (minor) {
            case 0:
                return channel.base_address & 0xFFFFFF;
            case 4:
                return channel.block_control.bits;
            case 8:
                return channel.channel_control.bits;
            default:
                break;
            }
            break;
        }
        case 7: {
            switch (minor) {
            case 0:
                return dma.dpcr.bits;
            case 4:
                return dma.dicr.bits;
            default:
                break;
            }
            break;
        }
        default:
            break;
        }
        spdlog::error("{}: Unhandled DMA read {:x}", __func__, offset);
        std::abort();
    }

    void WriteDMARegister(u32 offset, u32 val) {
        const u32 major = (offset & 0x70) >> 4;
        const u32 minor = offset & 0xF;

        switch (major) {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
        case 5:
        case 6: {
            DMA::Channel& channel = dma.channels[major];
            switch (minor) {
            case 0: {
                channel.base_address = val & 0xFFFFFF;
                break;
            }
            case 4: {
                channel.block_control.bits = val;
                break;
            }
            case 8: {
                channel.channel_control.bits = val;
                break;
            }
            default:
                break;
            }
            if (channel.IsActive()) {
                DMA::CHANNEL_HANDLERS[major](dma, ram);
            }
            return;
        }
        case 7: {
            switch (minor) {
            case 0: {
                dma.dpcr.bits = val;
                return;
            }
            case 4: {
                dma.dicr.bits = val;
                return;
            }
            default:
                break;
            }
            break;
        }
        default:
            break;
        }
        spdlog::error("{}: Unhandled DMA write {:x} <- {:08x} (major = {}, minor = {})", __func__,
                      offset, val, major, minor);
        std::abort();
    }

    [[nodiscard]] u32 ReadMemory32(u32 addr) const {
        if (addr % 4 != 0) [[unlikely]] {
            spdlog::critical("{}: Unaligned read {:08x}", __func__, addr);
            std::abort();
        }

        const u32 paddr = addr & REGION_MASKS[addr >> 29];

        if (const auto offset = Common::GetOffsetFromBase<BIOS_BASE, BIOS_SIZE>(paddr)) {
            return *reinterpret_cast<const u32*>(&bios.data[offset->value]);
        }

        if (const auto offset = Common::GetOffsetFromBase<RAM_BASE, RAM_SIZE>(paddr)) {
            return *reinterpret_cast<const u32*>(&ram[offset->value]);
        }

        if (const auto offset = Common::GetOffsetFromBase<IRQCTRL_BASE, IRQCTRL_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped read IRQCTRL {:08x}", __func__, addr);
            return 0;
        }

        if (const auto offset = Common::GetOffsetFromBase<DMA_BASE, DMA_SIZE>(paddr)) {
            return ReadDMARegister(offset->value);
        }

        if (const auto offset = Common::GetOffsetFromBase<GPU_BASE, GPU_SIZE>(paddr)) {
            switch (offset->value) {
            case 4: {
                // GPUSTAT: set bit 26, 27 and 28 to signal that the GPU is ready for DMA and CPU
                // access. Prevents BIOS deadlock.
                return 0x1c000000;
            }
            default: {
                spdlog::warn("{}: Unmapped read GPU {:08x}", __func__, addr);
                return 0;
            }
            }
        }

        if (const auto offset = Common::GetOffsetFromBase<TIMERS_BASE, TIMERS_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped read TIMERS {:08x}", __func__, addr);
            return 0;
        }

        spdlog::error("{}: Unmapped read {:08x}", __func__, addr);
        std::abort();
    }

    [[nodiscard]] u16 ReadMemory16(u32 addr) const {
        if (addr % 2 != 0) [[unlikely]] {
            spdlog::critical("{}: Unaligned read {:08x}", __func__, addr);
            std::abort();
        }

        const u32 paddr = addr & REGION_MASKS[addr >> 29];

        if (const auto offset = Common::GetOffsetFromBase<SPU_BASE, SPU_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped read SPU {:08x}", __func__, addr);
            return 0;
        }

        if (const auto offset = Common::GetOffsetFromBase<RAM_BASE, RAM_SIZE>(paddr)) {
            return *reinterpret_cast<const u16*>(&ram[offset->value]);
        }

        if (const auto offset = Common::GetOffsetFromBase<IRQCTRL_BASE, IRQCTRL_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped read IRQCTRL {:08x}", __func__, addr);
            return 0;
        }

        spdlog::error("{}: Unmapped read {:08x}", __func__, addr);
        std::abort();
    }

    [[nodiscard]] u8 ReadMemory8(u32 addr) const {
        const u32 paddr = addr & REGION_MASKS[addr >> 29];

        if (const auto offset = Common::GetOffsetFromBase<BIOS_BASE, BIOS_SIZE>(paddr)) {
            return bios.data[offset->value];
        }

        if (const auto offset = Common::GetOffsetFromBase<RAM_BASE, RAM_SIZE>(paddr)) {
            return ram[offset->value];
        }

        if (const auto offset =
                Common::GetOffsetFromBase<EXPANSION1_BASE, EXPANSION1_SIZE>(paddr)) {
            // No expansion implemented
            return 0xFF;
        }

        spdlog::error("{}: Unmapped read {:08x}", __func__, addr);
        std::abort();
    }

    void WriteMemory32(u32 addr, u32 val) {
        if (addr % 4 != 0) [[unlikely]] {
            spdlog::critical("{}: Unaligned read {:08x}", __func__, addr);
            std::abort();
        }

        const u32 paddr = addr & REGION_MASKS[addr >> 29];

        if (const auto offset = Common::GetOffsetFromBase<RAM_BASE, RAM_SIZE>(paddr)) {
            *reinterpret_cast<u32*>(&ram[offset->value]) = val;
            return;
        }

        if (const auto offset = Common::GetOffsetFromBase<MEMCTRL_BASE, MEMCTRL_SIZE>(paddr)) {
            switch (offset->value) {
            case 0: {
                if (val != 0x1F000000) {
                    spdlog::critical("{}: Bad expansion 1 base address {:08x}", __func__, val);
                    std::abort();
                }
                break;
            }
            case 4: {
                if (val != 0x1F802000) {
                    spdlog::critical("{}: Bad expansion 2 base address {:08x}", __func__, val);
                    std::abort();
                }
                break;
            }
            default: {
                spdlog::error("{}: Unmapped write MEMCONTROL {:08x} <- {:08x}", __func__, addr,
                              val);
            }
            }
            return;
        }

        if (const auto offset = Common::GetOffsetFromBase<MEMCTRL2_BASE, MEMCTRL2_SIZE>(paddr)) {
            return;
        }

        if (const auto offset = Common::GetOffsetFromBase<MEMCTRL3_BASE, MEMCTRL3_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped write MEMCTRL3 (CACHE_CONTROL) {:08x} <- {:08x}", __func__,
                         addr, val);
            return;
        }

        if (const auto offset = Common::GetOffsetFromBase<IRQCTRL_BASE, IRQCTRL_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped write IRQCTRL {:08x} <- {:08x}", __func__, addr, val);
            return;
        }

        if (const auto offset = Common::GetOffsetFromBase<DMA_BASE, DMA_SIZE>(paddr)) {
            WriteDMARegister(offset->value, val);
            return;
        }

        if (const auto offset = Common::GetOffsetFromBase<GPU_BASE, GPU_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped write GPU {:08x} <- {:08x}", __func__, addr, val);
            return;
        }

        if (const auto offset = Common::GetOffsetFromBase<TIMERS_BASE, TIMERS_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped write TIMERS {:08x} <- {:08x}", __func__, addr, val);
            return;
        }

        spdlog::error("{}: Unmapped write {:08x} <- {:08x}", __func__, addr, val);
        std::abort();
    }

    void WriteMemory16(u32 addr, u16 val) {
        if (addr % 2 != 0) [[unlikely]] {
            spdlog::critical("{}: Unaligned read {:08x}", __func__, addr);
            std::abort();
        }

        const u32 paddr = addr & REGION_MASKS[addr >> 29];

        if (const auto offset = Common::GetOffsetFromBase<RAM_BASE, RAM_SIZE>(paddr)) {
            *reinterpret_cast<u16*>(&ram[offset->value]) = val;
            return;
        }

        if (const auto offset = Common::GetOffsetFromBase<SPU_BASE, SPU_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped write SPU {:08x} <- {:04x}", __func__, addr, val);
            return;
        }

        if (const auto offset = Common::GetOffsetFromBase<TIMERS_BASE, TIMERS_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped write TIMERS {:08x} <- {:04x}", __func__, addr, val);
            return;
        }

        if (const auto offset = Common::GetOffsetFromBase<IRQCTRL_BASE, IRQCTRL_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped write IRQCONTROL {:08x} <- {:04x}", __func__, addr, val);
            return;
        }

        spdlog::error("{}: Unmapped write {:08x} <- {:04x}", __func__, addr, val);
        std::abort();
    }

    void WriteMemory8(u32 addr, u8 val) {
        const u32 paddr = addr & REGION_MASKS[addr >> 29];

        if (const auto offset = Common::GetOffsetFromBase<RAM_BASE, RAM_SIZE>(paddr)) {
            ram[offset->value] = val;
            return;
        }

        if (const auto offset =
                Common::GetOffsetFromBase<EXPANSION2_BASE, EXPANSION2_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped write EXPANSION 2 {:08x} <- {:04x}", __func__, addr, val);
            return;
        }
    }
};

System::System(BIOS::Image bios) : m_impl(std::make_unique<Impl>(this, std::move(bios))) {}

System::~System() = default;

MIPS::Interpreter& System::GetInterpreter() const {
    return m_impl->cpu;
}

u32 System::ReadMemory32(u32 addr) const {
    return m_impl->ReadMemory32(addr);
}

u16 System::ReadMemory16(u32 addr) const {
    return m_impl->ReadMemory16(addr);
}

u8 System::ReadMemory8(u32 addr) const {
    return m_impl->ReadMemory8(addr);
}

void System::WriteMemory32(u32 addr, u32 val) const {
    m_impl->WriteMemory32(addr, val);
}

void System::WriteMemory16(u32 addr, u16 val) const {
    m_impl->WriteMemory16(addr, val);
}

void System::WriteMemory8(u32 addr, u8 val) const {
    m_impl->WriteMemory8(addr, val);
}

} // namespace Core
