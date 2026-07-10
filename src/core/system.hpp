#pragma once

#include <memory>
#include <span>

#include "common/types.hpp"

namespace Core {

namespace Mips {
class Interpreter;
} // namespace Mips

namespace Bios {
struct Image;
} // namespace Bios

namespace Gpu {
class Gpu;
} // namespace Gpu

enum : u32 {
    BIOS_BASE = 0x1FC00000,
    BIOS_SIZE = 0x80000,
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
    CDROM_BASE = 0x1F801800,
    CDROM_SIZE = 0x10,
    SCRATCHPAD_BASE = 0x1F800000,
    SCRATCHPAD_SIZE = 0x400,
    PERIPHERALS_BASE = 0x1F801040,
    PERIPHERALS_SIZE = 0x20
};

class System {
public:
    explicit System(Bios::Image bios);
    ~System();

    System(const System&) = delete;
    System& operator=(const System&) = delete;

    System(System&&) = delete;
    System& operator=(System&&) = delete;

    [[nodiscard]] Mips::Interpreter& Interpreter() const noexcept;
    [[nodiscard]] Gpu::Gpu& Gpu() const noexcept;

    [[nodiscard]] u32 ReadMemory32(u32 addr) const noexcept;
    [[nodiscard]] u16 ReadMemory16(u32 addr) const noexcept;
    [[nodiscard]] u8 ReadMemory8(u32 addr) const noexcept;

    void WriteMemory32(u32 addr, u32 val) const noexcept;
    void WriteMemory16(u32 addr, u16 val) const noexcept;
    void WriteMemory8(u32 addr, u8 val) const noexcept;

    void RunFrame() const noexcept;

    void SideloadExe(std::span<const u8> exe) const noexcept;
    void CheckForTtyOutput() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace Core
