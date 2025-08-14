#include "core/system.hpp"

#include <spdlog/spdlog.h>

#include "common/types.hpp"
#include "core/bios.hpp"
#include "core/mips/interpreter.hpp"

namespace Core {

namespace {
constexpr std::array<u32, 8> REGION_MASKS = {
    0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, // KUSEG: 2048M
    0x7FFFFFFF,                                     // KSEG0: 512M
    0x1FFFFFFF,                                     // KSEG1: 512M
    0xFFFFFFFF, 0xFFFFFFFF                          // KSEG2: 1024M
};

enum : u32 {
    MEMCTRL_BASE = 0x1F801000,
    MEMCTRL_SIZE = 0x24,
    MEMCTRL2_BASE = 0x1F801060,
    MEMCTRL2_SIZE = 0x4,
    MEMCTRL3_BASE = 0xFFFE0130,
    MEMCTRL3_SIZE = 0x4,
    RAM_BASE = 0x00000000,
    RAM_SIZE = 0x200000,
    SPU_BASE = 0x1F801C00,
    SPU_SIZE = 0x280,
    EXPANSION1_BASE = 0x1F000000,
    EXPANSION1_SIZE = 0x80000,
    EXPANSION2_BASE = 0x1F802000,
    EXPANSION2_SIZE = 0x42,
    IRQCTRL_BASE = 0x1F801070,
    IRQCTRL_SIZE = 0x8,
    TIMERS_BASE = 0x1F801100,
    TIMERS_SIZE = 0x30,
    DMA_BASE = 0x1F801080,
    DMA_SIZE = 0x80,
    GPU_BASE = 0x1F801810,
    GPU_SIZE = 0x8,
};
} // namespace

struct System::Impl {
    MIPS::Interpreter cpu;
    BIOS::Image bios;
    std::array<u8, RAM_SIZE> ram{};

    explicit Impl(System* system, BIOS::Image bios) : cpu{system}, bios{std::move(bios)} {}

    [[nodiscard]] u32 ReadMemory32(u32 addr) const {
        if (addr % 4 != 0) [[unlikely]] {
            spdlog::critical("{}: Unaligned read {:08x}", __func__, addr);
            std::abort();
        }

        const u32 paddr = addr & REGION_MASKS[addr >> 29];

        if (const auto offset = Common::GetOffsetFromBase<BIOS::BASE, BIOS::SIZE>(paddr)) {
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
            spdlog::warn("{}: Unmapped read DMA {:08x}", __func__, addr);
            return 0;
        }

        if (const auto offset = Common::GetOffsetFromBase<GPU_BASE, GPU_SIZE>(paddr)) {
            switch (offset->value) {
            case 4: {
                // For now set bit 28 from GPUSTAT to signal that the GPU is ready to receive DMA
                // blocks
                return 0x10000000;
            }
            default: {
                spdlog::warn("{}: Unmapped read GPU {:08x}", __func__, addr);
                return 0;
            }
            }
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

        if (const auto offset = Common::GetOffsetFromBase<BIOS::BASE, BIOS::SIZE>(paddr)) {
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
            spdlog::warn("{}: Unmapped write DMA {:08x} <- {:08x}", __func__, addr, val);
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
