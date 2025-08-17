#pragma once

#include <memory>

#include "common/types.hpp"

namespace Core {

namespace MIPS {
class Interpreter;
} // namespace MIPS

namespace BIOS {
struct Image;
} // namespace BIOS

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
};

class System {
public:
    explicit System(BIOS::Image bios);
    ~System();

    System(const System&) = delete;
    System& operator=(const System&) = delete;

    System(System&&) = delete;
    System& operator=(System&&) = delete;

    MIPS::Interpreter& GetInterpreter() const;

    [[nodiscard]] u32 ReadMemory32(u32 addr) const;
    [[nodiscard]] u16 ReadMemory16(u32 addr) const;
    [[nodiscard]] u8 ReadMemory8(u32 addr) const;

    void WriteMemory32(u32 addr, u32 val) const;
    void WriteMemory16(u32 addr, u16 val) const;
    void WriteMemory8(u32 addr, u8 val) const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

} // namespace Core
