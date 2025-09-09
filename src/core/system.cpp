#include "core/system.hpp"

#include <fmt/base.h>
#include <spdlog/spdlog.h>

#include "common/defs.hpp"
#include "common/mem_access.hpp"
#include "common/types.hpp"
#include "core/bios.hpp"
#include "core/dma.hpp"
#include "core/gpu.hpp"
#include "core/mips/interpreter.hpp"

namespace Core {

namespace {
constexpr std::array<u32, 8> REGION_MASKS = {
    0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, // KUSEG: 2048M
    0x7FFFFFFF,                                     // KSEG0: 512M
    0x1FFFFFFF,                                     // KSEG1: 512M
    0xFFFFFFFF, 0xFFFFFFFF                          // KSEG2: 1024M
};

struct AddrOffset {
    u32 value;

    explicit AddrOffset(u32 value) : value{value} {}

    constexpr bool operator==(const AddrOffset& other) const = default;
};

template <u32 base, u32 size>
[[nodiscard]] constexpr std::optional<AddrOffset> TryOffset(u32 addr) {
    if ((addr >= base) && (addr < base + size)) {
        return AddrOffset{addr - base};
    }
    return {};
}
} // namespace

struct System::Impl {
    MIPS::Interpreter cpu;
    DMA::DMAControl dma;
    BIOS::Image bios;
    GPU::GPU gpu;
    std::array<u8, RAM_SIZE> ram{};
    std::string tty_buffer;
    std::array<u8, SCRATCHPAD_SIZE> scratch{};

    explicit Impl(System* system, BIOS::Image bios) : cpu{system}, bios{std::move(bios)} {}

    u32 ReadDMARegister(u32 offset) const {
        const u32 major = (offset >> 4) & 7;
        const u32 minor = offset & 0xF;
        spdlog::debug("System: ReadDMARegister major={}, minor={}", major, minor);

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
        spdlog::debug("System: WriteDMARegister major={}, minor={}", major, minor);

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
            case 0:
                channel.base_address = val & 0xFFFFFF;
                break;
            case 4:
                channel.block_control.bits = val;
                break;
            case 8:
                channel.channel_control.bits = val;
                break;
            default:
                break;
            }

            if (channel.IsActive()) {
                DMA::CHANNEL_HANDLERS[major](dma, gpu, ram);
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
                const bool prev_irq_pending = dma.dicr.IsInterruptPending();
                dma.dicr.bits = val;
                if (!prev_irq_pending && dma.dicr.IsInterruptPending()) {
                    // TODO: Set DMA interrupt flag
                }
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

    [[nodiscard]] u32 ReadMemory32(u32 addr) {
        if (addr % 4 != 0) [[unlikely]] {
            spdlog::critical("{}: Unaligned read {:08x}", __func__, addr);
            std::abort();
        }

        const u32 paddr = addr & REGION_MASKS[addr >> 29];

        if (const auto offset = TryOffset<BIOS_BASE, BIOS_SIZE>(paddr)) {
            return Common::Load<u32>(&bios.data[offset->value]);
        }

        if (const auto offset = TryOffset<RAM_BASE, RAM_SIZE>(paddr)) {
            return Common::Load<u32>(&ram[offset->value]);
        }

        if (const auto offset = TryOffset<IRQCTRL_BASE, IRQCTRL_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped read IRQCTRL {:08x}", __func__, addr);
            return 0;
        }

        if (const auto offset = TryOffset<DMA_BASE, DMA_SIZE>(paddr)) {
            return ReadDMARegister(offset->value);
        }

        if (const auto offset = TryOffset<GPU_BASE, GPU_SIZE>(paddr)) {
            switch (offset->value) {
            case 0:
                return gpu.ReadGP0();
            case 4:
                return gpu.ReadGP1();
            default: {
                spdlog::error("{}: Invalid GPU read at offset {}", __func__, offset->value);
                std::abort();
            }
            }
        }

        if (const auto offset = TryOffset<TIMERS_BASE, TIMERS_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped read TIMERS {:08x}", __func__, addr);
            return 0;
        }

        if (const auto offset = TryOffset<CDROM_BASE, CDROM_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped read CDROM {:08x}", __func__, addr);
            return 0;
        }

        if (const auto offset = TryOffset<SCRATCHPAD_BASE, SCRATCHPAD_SIZE>(paddr)) {
            return Common::Load<u32>(&scratch[offset->value]);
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

        if (const auto offset = TryOffset<SPU_BASE, SPU_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped read SPU {:08x}", __func__, addr);
            return 0;
        }

        if (const auto offset = TryOffset<RAM_BASE, RAM_SIZE>(paddr)) {
            return Common::Load<u16>(&ram[offset->value]);
        }

        if (const auto offset = TryOffset<IRQCTRL_BASE, IRQCTRL_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped read IRQCTRL {:08x}", __func__, addr);
            return 0;
        }

        if (const auto offset = TryOffset<SCRATCHPAD_BASE, SCRATCHPAD_SIZE>(paddr)) {
            return Common::Load<u16>(&scratch[offset->value]);
        }

        if (const auto offset = TryOffset<PERIPHERALS_BASE, PERIPHERALS_SIZE>(paddr)) {
            // spdlog::warn("{}: Unmapped read peripherals {:08x}", __func__, addr);
            return 0;
        }

        spdlog::error("{}: Unmapped read {:08x}", __func__, addr);
        std::abort();
    }

    [[nodiscard]] u8 ReadMemory8(u32 addr) const {
        const u32 paddr = addr & REGION_MASKS[addr >> 29];

        if (const auto offset = TryOffset<BIOS_BASE, BIOS_SIZE>(paddr)) {
            return bios.data[offset->value];
        }

        if (const auto offset = TryOffset<RAM_BASE, RAM_SIZE>(paddr)) {
            return ram[offset->value];
        }

        if (const auto offset = TryOffset<EXPANSION1_BASE, EXPANSION1_SIZE>(paddr)) {
            // No expansion implemented
            return 0xFF;
        }

        if (const auto offset = TryOffset<SCRATCHPAD_BASE, SCRATCHPAD_SIZE>(paddr)) {
            return scratch[offset->value];
        }

        if (const auto offset = TryOffset<PERIPHERALS_BASE, PERIPHERALS_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped read peripherals {:08x}", __func__, addr);
            return 0;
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

        if (const auto offset = TryOffset<RAM_BASE, RAM_SIZE>(paddr)) {
            Common::Store(&ram[offset->value], val);
            return;
        }

        if (const auto offset = TryOffset<MEMCTRL_BASE, MEMCTRL_SIZE>(paddr)) {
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

        if (const auto offset = TryOffset<MEMCTRL2_BASE, MEMCTRL2_SIZE>(paddr)) {
            return;
        }

        if (const auto offset = TryOffset<MEMCTRL3_BASE, MEMCTRL3_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped write MEMCTRL3 (CACHE_CONTROL) {:08x} <- {:08x}", __func__,
                         addr, val);
            return;
        }

        if (const auto offset = TryOffset<IRQCTRL_BASE, IRQCTRL_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped write IRQCTRL {:08x} <- {:08x}", __func__, addr, val);
            return;
        }

        if (const auto offset = TryOffset<DMA_BASE, DMA_SIZE>(paddr)) {
            WriteDMARegister(offset->value, val);
            return;
        }

        if (const auto offset = TryOffset<GPU_BASE, GPU_SIZE>(paddr)) {
            switch (offset->value) {
            case 0:
                gpu.WriteGP0(val);
                break;
            case 4:
                gpu.WriteGP1(val);
                break;
            default: {
                spdlog::error("{}: Invalid GPU write at offset {}", __func__, offset->value);
                std::abort();
            }
            }
            return;
        }

        if (const auto offset = TryOffset<TIMERS_BASE, TIMERS_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped write TIMERS {:08x} <- {:08x}", __func__, addr, val);
            return;
        }

        if (const auto offset = TryOffset<SCRATCHPAD_BASE, SCRATCHPAD_SIZE>(paddr)) {
            Common::Store(&scratch[offset->value], val);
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

        if (const auto offset = TryOffset<RAM_BASE, RAM_SIZE>(paddr)) {
            Common::Store(&ram[offset->value], val);
            return;
        }

        if (const auto offset = TryOffset<SPU_BASE, SPU_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped write SPU {:08x} <- {:04x}", __func__, addr, val);
            return;
        }

        if (const auto offset = TryOffset<TIMERS_BASE, TIMERS_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped write TIMERS {:08x} <- {:04x}", __func__, addr, val);
            return;
        }

        if (const auto offset = TryOffset<IRQCTRL_BASE, IRQCTRL_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped write IRQCONTROL {:08x} <- {:04x}", __func__, addr, val);
            return;
        }

        if (const auto offset = TryOffset<SCRATCHPAD_BASE, SCRATCHPAD_SIZE>(paddr)) {
            Common::Store(&scratch[offset->value], val);
            return;
        }

        if (const auto offset = TryOffset<PERIPHERALS_BASE, PERIPHERALS_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped write peripherals {:08x} <- {:04x}", __func__, addr, val);
            return;
        }

        spdlog::error("{}: Unmapped write {:08x} <- {:04x}", __func__, addr, val);
        std::abort();
    }

    void WriteMemory8(u32 addr, u8 val) {
        const u32 paddr = addr & REGION_MASKS[addr >> 29];

        if (const auto offset = TryOffset<RAM_BASE, RAM_SIZE>(paddr)) {
            ram[offset->value] = val;
            return;
        }

        if (const auto offset = TryOffset<EXPANSION2_BASE, EXPANSION2_SIZE>(paddr)) {
            spdlog::warn("{}: Unmapped write EXPANSION 2 {:08x} <- {:02x}", __func__, addr, val);
            return;
        }

        if (const auto offset = TryOffset<SCRATCHPAD_BASE, SCRATCHPAD_SIZE>(paddr)) {
            Common::Store(&scratch[offset->value], val);
            return;
        }

        spdlog::error("{}: Unmapped write {:08x} <- {:02x}", __func__, addr, val);
        std::abort();
    }

    void RunFrame() {
        //  33.8688 MHz / 60fps
        s32 cpu_cycles = 564480;
        while (cpu_cycles-- > 0) {
            cpu.Step();
            CheckForTTYOutput();
        }
    }

    void SideloadEXE(std::span<const u8> exe) noexcept {
        if (exe.size() < sizeof(BIOS::EXEHeader)) {
            spdlog::error("Sideloaded EXE is too small to contain a header");
            std::abort();
        }

        static constexpr u32 EXE_SIDELOAD_ADDR = 0x80030000;
        while (cpu.GetPC() != EXE_SIDELOAD_ADDR) {
            cpu.Step();
        }

        BIOS::EXEHeader header{};
        std::memcpy(&header, exe.data(), sizeof(header));

        const auto ascii_id = std::string(header.ascii_id.data());
        if (!ascii_id.starts_with("PS-X EXE")) {
            spdlog::error("Invalid EXE header ID, got '{}'", ascii_id);
            std::abort();
        }

        for (u32 i = 0; i < header.exe_size; ++i) {
            WriteMemory8(header.exe_load_address + i, exe[sizeof(header) + i]);
        }

        cpu.SetGPR(28, header.initial_r28);

        if (header.initial_sp_base != 0U) {
            const u32 sp = header.initial_sp_base + header.initial_sp_offset;
            cpu.SetGPR(29, sp);
            cpu.SetGPR(30, sp);
        }

        cpu.SetPC(header.initial_pc);

        spdlog::info("Sideloaded EXE at {:08x} with entry point at {:08x}", EXE_SIDELOAD_ADDR,
                     header.initial_pc);
    }

    ALWAYS_INLINE void CheckForTTYOutput() {
        const u32 pc = cpu.GetPC() & 0x1FFFFFFF;
        const u32 gpr9 = cpu.GetGPR(9);

        if ((pc == 0xA0 && gpr9 == 0x3C) || (pc == 0xB0 && gpr9 == 0x3D)) {
            const s8 c = static_cast<s8>(cpu.GetGPR(4));
            if (c == '\n') {
                fmt::println("{}", tty_buffer);
                tty_buffer.clear();
            } else {
                tty_buffer.push_back(c);
            }
        }
    }
};

System::System(BIOS::Image bios) : m_impl(std::make_unique<Impl>(this, std::move(bios))) {}

System::~System() = default;

MIPS::Interpreter& System::GetInterpreter() const noexcept {
    return m_impl->cpu;
}

GPU::GPU& System::GetGPU() const noexcept {
    return m_impl->gpu;
}

u32 System::ReadMemory32(u32 addr) const noexcept {
    return m_impl->ReadMemory32(addr);
}

u16 System::ReadMemory16(u32 addr) const noexcept {
    return m_impl->ReadMemory16(addr);
}

u8 System::ReadMemory8(u32 addr) const noexcept {
    return m_impl->ReadMemory8(addr);
}

void System::WriteMemory32(u32 addr, u32 val) const noexcept {
    m_impl->WriteMemory32(addr, val);
}

void System::WriteMemory16(u32 addr, u16 val) const noexcept {
    m_impl->WriteMemory16(addr, val);
}

void System::WriteMemory8(u32 addr, u8 val) const noexcept {
    m_impl->WriteMemory8(addr, val);
}

void System::RunFrame() const noexcept {
    m_impl->RunFrame();
}

void System::SideloadEXE(std::span<const u8> exe) const noexcept {
    m_impl->SideloadEXE(exe);
}

void System::CheckForTTYOutput() const noexcept {
    m_impl->CheckForTTYOutput();
}

} // namespace Core
