#pragma once

#include <dolphin/BitField.h>

#include <array>
#include <optional>
#include <utility>

#include "common/types.hpp"
#include "core/system.hpp"

namespace Core {
class System;

namespace MIPS {

union Instruction {
    u32 bits{};

    BitField<26, 6, u32> funct;
    BitField<0, 6, u32> subfunct;
    BitField<16, 5, u32> rt;
    BitField<21, 5, u32> rs;
    BitField<11, 5, u32> rd;
    BitField<0, 16, u32> imm;
    BitField<6, 5, u32> shift;
    BitField<0, 26, u32> target;
    BitField<21, 6, u32> cop_opcode;

    [[nodiscard]] u32 ImmSExt32() const {
        return static_cast<u32>(static_cast<s32>(static_cast<s16>(bits)));
    }
};

enum class ExcCode : u32 {
    INT = 0x0,  ///< External Interrupt
    MOD = 0x1,  ///< TLB modification (none such in PSX)
    TLBL = 0x2, ///< TLB load (none such in PSX)
    TLBS = 0x3, ///< TLB store (none such in PSX)
    AdEL = 0x4, ///< Address error, data load or instruction fetch
    AdES = 0x5, ///< Address error, data store.
    IBE = 0x6,  ///< Bus error on instruction fetch
    DBE = 0x7,  ///< Bus error on data load/store
    Sys = 0x8,  ///< Generated unconditionally by syscall instruction
    Bp = 0x9,   ///< Breakpoint - break instruction
    RI = 0xA,   ///< Reserved instruction
    CpU = 0xB,  ///< Coprocessor unusable
    Ovf = 0xC,  ///< Arithmetic overflow
};

class Interpreter {
public:
    explicit Interpreter(System* system);
    ~Interpreter() = default;

    Interpreter(const Interpreter&) = delete;
    Interpreter& operator=(const Interpreter&) = delete;

    Interpreter(Interpreter&&) = delete;
    Interpreter& operator=(Interpreter&&) = delete;

    [[nodiscard]] u32 GetPC() const {
        return m_pc;
    }

    void SetPC(u32 pc) {
        m_pc = pc;
        m_next_pc = pc + 4;
    }

    [[nodiscard]] u32 GetGPR(u32 idx) const {
        return m_gpr[idx];
    }

    void SetGPR(u32 idx, u32 val) {
        if (m_pending_load && m_pending_load->first == idx) {
            m_pending_load.reset();
        }

        m_gpr[idx] = val;
        m_gpr[0] = 0;
    }

    void Step();

private:
    bool IsCacheIsolated() const;
    void TriggerException(ExcCode cause);
    void Branch(u32 offset);
    void WriteGPR(u32 index, u32 value);
    void AddPendingLoad(u32 index, u32 value);
    void CommitPendingLoad();

    Core::System* m_system;
    std::array<u32, 32> m_gpr{};
    std::array<u32, 16> m_cop0{};
    std::optional<std::pair<u32, u32>> m_pending_load;
    u32 m_pc;
    u32 m_next_pc;
    u32 m_saved_pc;
    u32 m_hi;
    u32 m_lo;
    bool m_branch{};
    bool m_delay_slot{};

    using OpHandler = void (*)(Interpreter&, Instruction);
    static const std::array<OpHandler, 64> PRIMARY_OP_HANDLERS;
    static const std::array<OpHandler, 64> SPECIAL_OP_HANDLERS;

    static void IllegalInstruction(Interpreter& interp, Instruction inst) noexcept;

    static void BXX(Interpreter& interp, Instruction inst) noexcept;
    static void J(Interpreter& interp, Instruction inst) noexcept;
    static void JAL(Interpreter& interp, Instruction inst) noexcept;
    static void BEQ(Interpreter& interp, Instruction inst) noexcept;
    static void BNE(Interpreter& interp, Instruction inst) noexcept;
    static void BLEZ(Interpreter& interp, Instruction inst) noexcept;
    static void BGTZ(Interpreter& interp, Instruction inst) noexcept;
    static void ADDI(Interpreter& interp, Instruction inst) noexcept;
    static void ADDIU(Interpreter& interp, Instruction inst) noexcept;
    static void SLTI(Interpreter& interp, Instruction inst) noexcept;
    static void SLTIU(Interpreter& interp, Instruction inst) noexcept;
    static void ANDI(Interpreter& interp, Instruction inst) noexcept;
    static void ORI(Interpreter& interp, Instruction inst) noexcept;
    static void XORI(Interpreter& interp, Instruction inst) noexcept;
    static void LUI(Interpreter& interp, Instruction inst) noexcept;
    static void COP0(Interpreter& interp, Instruction inst) noexcept;
    static void MFC0(Interpreter& interp, Instruction inst) noexcept;
    static void MTC0(Interpreter& interp, Instruction inst) noexcept;
    static void RFE(Interpreter& interp, Instruction inst) noexcept;
    static void COP1(Interpreter& interp, Instruction inst) noexcept;
    static void COP2(Interpreter& interp, Instruction inst) noexcept;
    static void COP3(Interpreter& interp, Instruction inst) noexcept;
    static void LB(Interpreter& interp, Instruction inst) noexcept;
    static void LH(Interpreter& interp, Instruction inst) noexcept;
    static void LWL(Interpreter& interp, Instruction inst) noexcept;
    static void LW(Interpreter& interp, Instruction inst) noexcept;
    static void LBU(Interpreter& interp, Instruction inst) noexcept;
    static void LHU(Interpreter& interp, Instruction inst) noexcept;
    static void LWR(Interpreter& interp, Instruction inst) noexcept;
    static void SB(Interpreter& interp, Instruction inst) noexcept;
    static void SH(Interpreter& interp, Instruction inst) noexcept;
    static void SWL(Interpreter& interp, Instruction inst) noexcept;
    static void SW(Interpreter& interp, Instruction inst) noexcept;
    static void SWR(Interpreter& interp, Instruction inst) noexcept;
    static void LWC0(Interpreter& interp, Instruction inst) noexcept;
    static void LWC1(Interpreter& interp, Instruction inst) noexcept;
    static void LWC2(Interpreter& interp, Instruction inst) noexcept;
    static void LWC3(Interpreter& interp, Instruction inst) noexcept;
    static void SWC0(Interpreter& interp, Instruction inst) noexcept;
    static void SWC1(Interpreter& interp, Instruction inst) noexcept;
    static void SWC2(Interpreter& interp, Instruction inst) noexcept;
    static void SWC3(Interpreter& interp, Instruction inst) noexcept;

    static void SLL(Interpreter& interp, Instruction inst) noexcept;
    static void SRL(Interpreter& interp, Instruction inst) noexcept;
    static void SRA(Interpreter& interp, Instruction inst) noexcept;
    static void SLLV(Interpreter& interp, Instruction inst) noexcept;
    static void SRLV(Interpreter& interp, Instruction inst) noexcept;
    static void SRAV(Interpreter& interp, Instruction inst) noexcept;
    static void JR(Interpreter& interp, Instruction inst) noexcept;
    static void JALR(Interpreter& interp, Instruction inst) noexcept;
    static void SYSCALL(Interpreter& interp, Instruction inst) noexcept;
    static void BREAK(Interpreter& interp, Instruction inst) noexcept;
    static void MFHI(Interpreter& interp, Instruction inst) noexcept;
    static void MTHI(Interpreter& interp, Instruction inst) noexcept;
    static void MFLO(Interpreter& interp, Instruction inst) noexcept;
    static void MTLO(Interpreter& interp, Instruction inst) noexcept;
    static void MULT(Interpreter& interp, Instruction inst) noexcept;
    static void MULTU(Interpreter& interp, Instruction inst) noexcept;
    static void DIV(Interpreter& interp, Instruction inst) noexcept;
    static void DIVU(Interpreter& interp, Instruction inst) noexcept;
    static void ADD(Interpreter& interp, Instruction inst) noexcept;
    static void ADDU(Interpreter& interp, Instruction inst) noexcept;
    static void SUB(Interpreter& interp, Instruction inst) noexcept;
    static void SUBU(Interpreter& interp, Instruction inst) noexcept;
    static void AND(Interpreter& interp, Instruction inst) noexcept;
    static void OR(Interpreter& interp, Instruction inst) noexcept;
    static void XOR(Interpreter& interp, Instruction inst) noexcept;
    static void NOR(Interpreter& interp, Instruction inst) noexcept;
    static void SLT(Interpreter& interp, Instruction inst) noexcept;
    static void SLTU(Interpreter& interp, Instruction inst) noexcept;
};

} // namespace MIPS
} // namespace Core
