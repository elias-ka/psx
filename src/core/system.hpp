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
