#include "core/mips/interpreter.hpp"

#include <spdlog/spdlog.h>

#include <algorithm>
#include <array>
#include <concepts>
#include <utility>

#include "common/defs.hpp"
#include "common/types.hpp"
#include "core/system.hpp"

namespace Core::MIPS {

namespace {
// clang-format off
// Number       Mnemonic	Name	                            R/W
// ----------------------------------------------------------------
// cop0r0-r2    N/A
// cop0r3       BPC	        Breakpoint Program Counter          R/W
// cop0r4       N/A
// cop0r5       BDA	        Breakpoint Data Address             R/W
// cop0r6       TAR	        Target Address                      R
// cop0r7       DCIC        Debug and Cache Invalidate Control  R/W
// cop0r8       BadA        Bad Address	                        R
// cop0r9       BDAM        Breakpoint Data Address Mask        R/W
// cop0r10      N/A
// cop0r11      BPCM        Breakpoint Program Counter Mask     R/W
// cop0r12      SR	        Status Register                     R/W
// cop0r13      CAUSE       Cause of the last exception         R
// cop0r14      EPC	        Exception Program Counter           R
// cop0r15      PRID        Processor Revision Identifier       R
// cop0r16-r31	            Garbage
// cop0r32-r63  N/A	        Control regs
// clang-format on
enum : u32 {
  COP0_BPC = 3,
  COP0_BDA = 5,
  COP0_TAR = 6,
  COP0_DCIC = 7,
  COP0_BADA = 8,
  COP0_BDAM = 9,
  COP0_BPCM = 11,
  COP0_SR = 12,
  COP0_CAUSE = 13,
  COP0_EPC = 14,
  COP0_PRID = 15
};

// clang-format off
//   0     IEc Current Interrupt Enable  (0=Disable, 1=Enable) ;rfe pops IUp here
//   1     KUc Current Kernel/User Mode  (0=Kernel, 1=User)    ;rfe pops KUp here
//   2     IEp Previous Interrupt Enable                       ;rfe pops IUo here
//   3     KUp Previous Kernel/User Mode                       ;rfe pops KUo here
//   4     IEo Old Interrupt Enable                        ;left unchanged by rfe
//   5     KUo Old Kernel/User Mode                        ;left unchanged by rfe
//   6-7   -   Not used (zero)
//   8-15  Im  8 bit interrupt mask fields. When set the corresponding
//             interrupts are allowed to cause an exception.
//   16    Isc Isolate Cache (0=No, 1=Isolate)
//               When isolated, all load and store operations are targetted
//               to the Data cache, and never the main memory.
//               (Used by PSX Kernel, in combination with Port FFFE0130h)
//   17    Swc Swapped cache mode (0=Normal, 1=Swapped)
//               Instruction cache will act as Data cache and vice versa.
//               Use only with Isc to access & invalidate Instr. cache entries.
//               (Not used by PSX Kernel)
//   18    PZ  When set cache parity bits are written as 0.
//   19    CM  Shows the result of the last load operation with the D-cache
//             isolated. It gets set if the cache really contained data
//             for the addressed memory location.
//   20    PE  Cache parity error (Does not cause exception)
//   21    TS  TLB shutdown. Gets set if a programm address simultaneously
//             matches 2 TLB entries.
//             (initial value on reset allows to detect extended CPU version?)
//   22    BEV Boot exception vectors in RAM/ROM (0=RAM/KSEG0, 1=ROM/KSEG1)
//   23-24 -   Not used (zero)
//   25    RE  Reverse endianness   (0=Normal endianness, 1=Reverse endianness)
//               Reverses the byte order in which data is stored in
//               memory. (lo-hi -> hi-lo)
//               (Affects only user mode, not kernel mode) (?)
//               (The bit doesn't exist in PSX ?)
//   26-27 -   Not used (zero)
//   28    CU0 COP0 Enable (0=Enable only in Kernel Mode, 1=Kernel and User
//   Mode) 29    CU1 COP1 Enable (0=Disable, 1=Enable) (none in PSX) 30    CU2
//   COP2 Enable (0=Disable, 1=Enable) (GTE in PSX) 31    CU3 COP3 Enable
//   (0=Disable, 1=Enable) (none in PSX)
// clang-format on
enum : u32 {
  SR_IEC = 0x0,
  SR_KUC = 0x2,
  SR_IEP = 0x4,
  SR_KUP = 0x8,
  SR_IEO = 0x10,
  SR_KUO = 0x20,
  SR_IM = 0xFF00,
  SR_ISC = 0x10000,
  SR_SWC = 0x20000,
  SR_PZ = 0x40000,
  SR_CM = 0x80000,
  SR_PE = 0x100000,
  SR_TS = 0x200000,
  SR_BEV = 0x400000,
  SR_RE = 0x2000000,
  SR_CU0 = 0x10000000,
  SR_CU1 = 0x20000000,
  SR_CU2 = 0x40000000,
  SR_CU3 = 0x80000000
};

} // namespace

const auto Interpreter::SPECIAL_OP_HANDLERS = [] consteval {
  std::array<Interpreter::OpHandler, 64> table = {};
  table.fill(&Interpreter::IllegalInstruction);
  table[0x00] = &Interpreter::SLL;
  table[0x02] = &Interpreter::SRL;
  table[0x03] = &Interpreter::SRA;
  table[0x04] = &Interpreter::SLLV;
  table[0x06] = &Interpreter::SRLV;
  table[0x07] = &Interpreter::SRAV;
  table[0x08] = &Interpreter::JR;
  table[0x09] = &Interpreter::JALR;
  table[0x0C] = &Interpreter::SYSCALL;
  table[0x0D] = &Interpreter::BREAK;
  table[0x10] = &Interpreter::MFHI;
  table[0x11] = &Interpreter::MTHI;
  table[0x12] = &Interpreter::MFLO;
  table[0x13] = &Interpreter::MTLO;
  table[0x18] = &Interpreter::MULT;
  table[0x19] = &Interpreter::MULTU;
  table[0x1A] = &Interpreter::DIV;
  table[0x1B] = &Interpreter::DIVU;
  table[0x20] = &Interpreter::ADD;
  table[0x21] = &Interpreter::ADDU;
  table[0x22] = &Interpreter::SUB;
  table[0x23] = &Interpreter::SUBU;
  table[0x24] = &Interpreter::AND;
  table[0x25] = &Interpreter::OR;
  table[0x26] = &Interpreter::XOR;
  table[0x27] = &Interpreter::NOR;
  table[0x2A] = &Interpreter::SLT;
  table[0x2B] = &Interpreter::SLTU;
  return table;
}();

const auto Interpreter::PRIMARY_OP_HANDLERS = [] consteval {
  std::array<Interpreter::OpHandler, 64> table = {};
  table.fill(&Interpreter::IllegalInstruction);
  table[0x00] = [](auto& interp, auto inst) {
    SPECIAL_OP_HANDLERS[inst.subfunct](interp, inst);
  };
  table[0x01] = &Interpreter::BXX;
  table[0x02] = &Interpreter::J;
  table[0x03] = &Interpreter::JAL;
  table[0x04] = &Interpreter::BEQ;
  table[0x05] = &Interpreter::BNE;
  table[0x06] = &Interpreter::BLEZ;
  table[0x07] = &Interpreter::BGTZ;
  table[0x08] = &Interpreter::ADDI;
  table[0x09] = &Interpreter::ADDIU;
  table[0x0A] = &Interpreter::SLTI;
  table[0x0B] = &Interpreter::SLTIU;
  table[0x0C] = &Interpreter::ANDI;
  table[0x0D] = &Interpreter::ORI;
  table[0x0E] = &Interpreter::XORI;
  table[0x0F] = &Interpreter::LUI;
  table[0x10] = &Interpreter::COP0;
  table[0x11] = &Interpreter::COP1;
  table[0x12] = &Interpreter::COP2;
  table[0x13] = &Interpreter::COP3;
  table[0x20] = &Interpreter::LB;
  table[0x21] = &Interpreter::LH;
  table[0x22] = &Interpreter::LWL;
  table[0x23] = &Interpreter::LW;
  table[0x24] = &Interpreter::LBU;
  table[0x25] = &Interpreter::LHU;
  table[0x26] = &Interpreter::LWR;
  table[0x28] = &Interpreter::SB;
  table[0x29] = &Interpreter::SH;
  table[0x2A] = &Interpreter::SWL;
  table[0x2B] = &Interpreter::SW;
  table[0x2E] = &Interpreter::SWR;
  table[0x30] = &Interpreter::LWC0;
  table[0x31] = &Interpreter::LWC1;
  table[0x32] = &Interpreter::LWC2;
  table[0x33] = &Interpreter::LWC3;
  table[0x38] = &Interpreter::SWC0;
  table[0x39] = &Interpreter::SWC1;
  table[0x3A] = &Interpreter::SWC2;
  table[0x3B] = &Interpreter::SWC3;
  return table;
}();

Interpreter::Interpreter(System* system)
    : m_system{system}, m_pc{0xBFC00000}, m_next_pc{m_pc + 4}, m_saved_pc{m_pc},
      m_hi{0xDEADBEEF}, m_lo{0xDEADBEEF} {
  std::ranges::fill(m_gpr, 0xDEADBEEF);
  std::ranges::fill(m_cop0, 0);
  m_gpr[0] = 0;
  m_cop0[COP0_PRID] = 0x00000002;
}

ALWAYS_INLINE bool Interpreter::IsCacheIsolated() const {
  return (m_cop0[COP0_SR] & 0x10000) != 0;
}

void Interpreter::TriggerException(ExcCode cause) {
  const u32 mode = m_cop0[COP0_SR] & 0x3FU;
  m_cop0[COP0_SR] &= ~0x3FU;
  m_cop0[COP0_SR] |= (mode << 2) & 0x3FU;

  m_cop0[COP0_CAUSE] = std::to_underlying(cause) << 2;
  m_cop0[COP0_EPC] = m_saved_pc;

  if (m_delay_slot) {
    m_cop0[COP0_EPC] -= 4;
    m_cop0[COP0_CAUSE] |= 1U << 31;
  }

  SetPC((((m_cop0[COP0_SR] >> 22) & 1) != 0U) ? 0xBFC00180 : 0x80000080);
}

ALWAYS_INLINE void Interpreter::Branch(u32 offset) {
  m_branch = true;
  m_next_pc += (offset << 2) - 4;
}

ALWAYS_INLINE void Interpreter::AddPendingLoad(u32 reg, u32 val) {
  const auto [pending_reg, pending_val] = m_pending_load;
  if (pending_reg != reg) {
    SetGPR(pending_reg, pending_val);
  }
  m_pending_load = {reg, val};
}

ALWAYS_INLINE void Interpreter::CommitPendingLoad() {
  const auto [reg, val] = std::exchange(m_pending_load, {0, 0});
  SetGPR(reg, val);
}

void Interpreter::Step() {
  m_saved_pc = m_pc;

  if (m_saved_pc % 4 != 0) {
    TriggerException(ExcCode::AdEL);
    return;
  }

  const Instruction inst = {m_system->ReadMemory32(m_pc)};

  SetPC(m_next_pc);

  m_delay_slot = std::exchange(m_branch, false);

  PRIMARY_OP_HANDLERS[inst.funct](*this, inst);
}

ALWAYS_INLINE void Interpreter::IllegalInstruction(Interpreter& interp,
                                                   Instruction inst) noexcept {
  interp.CommitPendingLoad();
  spdlog::error("Interpreter: Illegal instruction {:08x} (primary = {:x}, "
                "secondary = {:x}) "
                "at PC = {:08x}",
                inst.bits, inst.funct, inst.subfunct, interp.m_pc);
  interp.TriggerException(ExcCode::RI);
}

namespace {

template <std::integral T>
ALWAYS_INLINE constexpr bool HasAddOverflowed(T lhs, T rhs, T result) {
  if constexpr (std::is_signed_v<T>) {
    return ((lhs ^ result) & (rhs ^ result)) < 0;
  }
  return result < lhs;
}

template <std::integral T>
ALWAYS_INLINE constexpr bool HasSubOverflowed(T lhs, T rhs, T result) {
  if constexpr (std::is_signed_v<T>) {
    return ((lhs ^ rhs) & (lhs ^ result)) < 0;
  }
  return result > lhs;
}

} // namespace

// Various branch instructions: BGEZ, BLTZ, BGEZAL and BLTZAL.
ALWAYS_INLINE void Interpreter::BXX(Interpreter& interp,
                                    Instruction inst) noexcept {
  const auto is_bgez = ((inst.bits >> 16) & 1) != 0;
  const auto is_link = ((inst.bits >> 17) & 0xF) == 0x8;
  const auto rs = static_cast<s32>(interp.m_gpr[inst.rs]);

  interp.CommitPendingLoad();

  if (is_link) {
    interp.SetGPR(31, interp.m_next_pc);
  }

  const bool cond = is_bgez ? (rs >= 0) : (rs < 0);
  if (cond) {
    interp.Branch(inst.Imm16SE());
  }
}

ALWAYS_INLINE void Interpreter::J(Interpreter& interp,
                                  Instruction inst) noexcept {
  u32& next_pc = interp.m_next_pc;
  next_pc = (next_pc & 0xF0000000) | (inst.target << 2);
  interp.CommitPendingLoad();
}

ALWAYS_INLINE void Interpreter::JAL(Interpreter& interp,
                                    Instruction inst) noexcept {
  interp.SetGPR(31, interp.m_next_pc);
  J(interp, inst);
}

ALWAYS_INLINE void Interpreter::BEQ(Interpreter& interp,
                                    Instruction inst) noexcept {
  const auto& gpr = interp.m_gpr;
  if (gpr[inst.rs] == gpr[inst.rt]) {
    interp.Branch(inst.Imm16SE());
  }
  interp.CommitPendingLoad();
}

ALWAYS_INLINE void Interpreter::BNE(Interpreter& interp,
                                    Instruction inst) noexcept {
  const auto& gpr = interp.m_gpr;
  if (gpr[inst.rs] != gpr[inst.rt]) {
    interp.Branch(inst.Imm16SE());
  }
  interp.CommitPendingLoad();
}

ALWAYS_INLINE void Interpreter::BLEZ(Interpreter& interp,
                                     Instruction inst) noexcept {
  const auto& gpr = interp.m_gpr;
  if (static_cast<s32>(gpr[inst.rs]) <= 0) {
    interp.Branch(inst.Imm16SE());
  }
  interp.CommitPendingLoad();
}

ALWAYS_INLINE void Interpreter::BGTZ(Interpreter& interp,
                                     Instruction inst) noexcept {
  const auto& gpr = interp.m_gpr;
  if (static_cast<s32>(gpr[inst.rs]) > 0) {
    interp.Branch(inst.Imm16SE());
  }
  interp.CommitPendingLoad();
}

ALWAYS_INLINE void Interpreter::ADDI(Interpreter& interp,
                                     Instruction inst) noexcept {
  const auto& gpr = interp.m_gpr;
  const s32 s = static_cast<s32>(gpr[inst.rs]);
  const s32 i = static_cast<s32>(inst.Imm16SE());
  const s32 v = s + i;

  interp.CommitPendingLoad();

  if (HasAddOverflowed(s, i, v)) {
    interp.TriggerException(ExcCode::Ovf);
  } else {
    interp.SetGPR(inst.rt, static_cast<u32>(v));
  }
}

ALWAYS_INLINE void Interpreter::ADDIU(Interpreter& interp,
                                      Instruction inst) noexcept {
  const auto& gpr = interp.m_gpr;
  const auto v = gpr[inst.rs] + inst.Imm16SE();

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rt, v);
}

ALWAYS_INLINE void Interpreter::SLTI(Interpreter& interp,
                                     Instruction inst) noexcept {
  const auto& gpr = interp.m_gpr;
  const s32 s = static_cast<s32>(gpr[inst.rs]);
  const s32 i = static_cast<s32>(inst.Imm16SE());

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rt, static_cast<u32>(s < i));
}

ALWAYS_INLINE void Interpreter::SLTIU(Interpreter& interp,
                                      Instruction inst) noexcept {
  const auto& gpr = interp.m_gpr;
  const auto v = static_cast<u32>(gpr[inst.rs] < inst.Imm16SE());

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rt, v);
}

ALWAYS_INLINE void Interpreter::ANDI(Interpreter& interp,
                                     Instruction inst) noexcept {
  const auto& gpr = interp.m_gpr;
  const auto v = gpr[inst.rs] & inst.imm;

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rt, v);
}

ALWAYS_INLINE void Interpreter::ORI(Interpreter& interp,
                                    Instruction inst) noexcept {
  const auto& gpr = interp.m_gpr;
  const auto v = gpr[inst.rs] | inst.imm;

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rt, v);
}

ALWAYS_INLINE void Interpreter::XORI(Interpreter& interp,
                                     Instruction inst) noexcept {
  const auto& gpr = interp.m_gpr;
  const auto v = gpr[inst.rs] ^ inst.imm;

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rt, v);
}

ALWAYS_INLINE void Interpreter::LUI(Interpreter& interp,
                                    Instruction inst) noexcept {
  interp.CommitPendingLoad();
  interp.SetGPR(inst.rt, (inst.imm << 16));
}

ALWAYS_INLINE void Interpreter::COP0(Interpreter& interp,
                                     Instruction inst) noexcept {
  switch (inst.cop_opcode) {
  case 0x00:
    MFC0(interp, inst);
    break;
  case 0x04:
    MTC0(interp, inst);
    break;
  case 0x10:
    RFE(interp, inst);
    break;
  default:
    spdlog::error("{}: Unhandled COP0 instruction {:08x}", __func__,
                  inst.cop_opcode);
    std::abort();
  }
}

ALWAYS_INLINE void Interpreter::MFC0(Interpreter& interp,
                                     Instruction inst) noexcept {
  interp.AddPendingLoad(inst.rt, interp.m_cop0[inst.rd]);
}

ALWAYS_INLINE void Interpreter::MTC0(Interpreter& interp,
                                     Instruction inst) noexcept {
  const auto& gpr = interp.m_gpr;
  const u32 val = gpr[inst.rt];

  interp.CommitPendingLoad();

  switch (inst.rd) {
  case 3:
  case 5:
  case 6:
  case 7:
  case 9:
  case 11:
    if (val != 0U) {
      spdlog::critical("{}: MTC0 unhandled write cop0r{} <- {:08x}", __func__,
                       inst.rd, val);
      std::abort();
    }
    break;
  case 12:
    interp.m_cop0[COP0_SR] = val;
    break;
  case 13:
    interp.m_cop0[COP0_CAUSE] = val;
    break;
  default: {
    spdlog::critical("{}: MTC0 unhandled register {:08x}", __func__, inst.rd);
    std::abort();
  }
  }
}

ALWAYS_INLINE void Interpreter::RFE(Interpreter& interp,
                                    Instruction inst) noexcept {
  if ((inst.bits & 0x3F) != 0b010000) {
    spdlog::critical("Invalid cop0 instruction: {}", inst.bits);
    std::abort();
  }

  interp.CommitPendingLoad();

  const u32 mode = interp.m_cop0[COP0_SR] & 0x3F;
  interp.m_cop0[COP0_SR] &= 0xFFFFFFF0;
  interp.m_cop0[COP0_SR] |= mode >> 2;
}

ALWAYS_INLINE void Interpreter::COP1(Interpreter& interp,
                                     Instruction /*inst*/) noexcept {
  interp.CommitPendingLoad();
  interp.TriggerException(ExcCode::CpU);
}

ALWAYS_INLINE void Interpreter::COP2(Interpreter& /*interp*/,
                                     Instruction inst) noexcept {
  spdlog::error("Interpreter: {} unimplemented GTE instruction {:08x}",
                __func__, inst.bits);
  std::abort();
}

ALWAYS_INLINE void Interpreter::COP3(Interpreter& interp,
                                     Instruction /*inst*/) noexcept {
  interp.TriggerException(ExcCode::CpU);
}

ALWAYS_INLINE void Interpreter::LB(Interpreter& interp,
                                   Instruction inst) noexcept {
  const u32 addr = interp.m_gpr[inst.rs] + inst.Imm16SE();
  const s8 val = static_cast<s8>(interp.m_system->ReadMemory8(addr));
  interp.AddPendingLoad(inst.rt, static_cast<u32>(val));
}

ALWAYS_INLINE void Interpreter::LH(Interpreter& interp,
                                   Instruction inst) noexcept {
  const auto& gpr = interp.m_gpr;
  const u32 addr = gpr[inst.rs] + inst.Imm16SE();
  if (addr % 2 == 0) {
    const s16 val = static_cast<s16>(interp.m_system->ReadMemory16(addr));
    interp.AddPendingLoad(inst.rt, static_cast<s32>(val));
  } else {
    interp.CommitPendingLoad();
    interp.TriggerException(ExcCode::AdEL);
  }
}

ALWAYS_INLINE void Interpreter::LWL(Interpreter& interp,
                                    Instruction inst) noexcept {
  const auto addr = interp.m_gpr[inst.rs] + inst.Imm16SE();

  const auto [pending_reg, pending_val] = interp.m_pending_load;
  const auto cur_v =
      (pending_reg == inst.rt) ? pending_val : interp.m_gpr[inst.rt];

  const auto aligned_word = interp.m_system->ReadMemory32(addr & ~3);

  const auto shift = 8 * ((addr & 3) ^ 3);
  const auto mask = 0xFFFFFFFF << shift;

  const auto new_v = (cur_v & ~mask) | (aligned_word << shift);

  interp.AddPendingLoad(inst.rt, new_v);
}

ALWAYS_INLINE void Interpreter::LW(Interpreter& interp,
                                   Instruction inst) noexcept {
  const u32 addr = interp.m_gpr[inst.rs] + inst.Imm16SE();

  if (addr % 4 == 0) {
    if (interp.IsCacheIsolated()) {
      return;
    }
    const u32 val = interp.m_system->ReadMemory32(addr);
    interp.AddPendingLoad(inst.rt, val);
  } else {
    interp.CommitPendingLoad();
    interp.TriggerException(ExcCode::AdEL);
  }
}

ALWAYS_INLINE void Interpreter::LBU(Interpreter& interp,
                                    Instruction inst) noexcept {
  const u32 addr = interp.m_gpr[inst.rs] + inst.Imm16SE();
  const u8 val = interp.m_system->ReadMemory8(addr);
  interp.AddPendingLoad(inst.rt, static_cast<u32>(val));
}

ALWAYS_INLINE void Interpreter::LHU(Interpreter& interp,
                                    Instruction inst) noexcept {
  const auto& gpr = interp.m_gpr;
  const u32 addr = gpr[inst.rs] + inst.Imm16SE();

  if (addr % 2 == 0) {
    const auto val = interp.m_system->ReadMemory16(addr);
    interp.AddPendingLoad(inst.rt, static_cast<u32>(val));
  } else {
    interp.CommitPendingLoad();
    interp.TriggerException(ExcCode::AdEL);
  }
}

ALWAYS_INLINE void Interpreter::LWR(Interpreter& interp,
                                    Instruction inst) noexcept {
  const auto addr = interp.m_gpr[inst.rs] + inst.Imm16SE();

  const auto [pending_reg, pending_val] = interp.m_pending_load;
  const auto cur_v =
      (pending_reg == inst.rt) ? pending_val : interp.m_gpr[inst.rt];

  const auto aligned_word = interp.m_system->ReadMemory32(addr & ~3);

  const auto shift = 8 * (addr & 3);
  const auto mask = 0xFFFFFFFF >> shift;

  const auto new_v = (cur_v & ~mask) | (aligned_word >> shift);

  interp.AddPendingLoad(inst.rt, new_v);
}

ALWAYS_INLINE void Interpreter::SB(Interpreter& interp,
                                   Instruction inst) noexcept {
  const u32 addr = interp.m_gpr[inst.rs] + inst.Imm16SE();
  const u8 val = static_cast<u8>(interp.m_gpr[inst.rt]);

  interp.CommitPendingLoad();

  if (interp.IsCacheIsolated()) {
    return;
  }

  interp.m_system->WriteMemory8(addr, val);
}

ALWAYS_INLINE void Interpreter::SH(Interpreter& interp,
                                   Instruction inst) noexcept {
  const u32 addr = interp.m_gpr[inst.rs] + inst.Imm16SE();
  const u16 val = static_cast<u16>(interp.m_gpr[inst.rt]);

  interp.CommitPendingLoad();

  if (interp.IsCacheIsolated()) {
    return;
  }

  if (addr % 2 == 0) {
    interp.m_system->WriteMemory16(addr, val);
  } else {
    interp.TriggerException(ExcCode::AdES);
  }
}

ALWAYS_INLINE void Interpreter::SWL(Interpreter& interp,
                                    Instruction inst) noexcept {
  const auto addr = interp.m_gpr[inst.rs] + inst.Imm16SE();
  const auto v = interp.m_gpr[inst.rt];

  const auto cur_mem = interp.m_system->ReadMemory32(addr & ~3);

  const auto shift = 8 * ((addr & 3) ^ 3);
  const auto mask = 0xFFFFFFFF >> shift;
  const auto new_mem = (cur_mem & ~mask) | (v >> shift);

  interp.m_system->WriteMemory32(addr & ~3, new_mem);
}

ALWAYS_INLINE void Interpreter::SW(Interpreter& interp,
                                   Instruction inst) noexcept {
  const u32 addr = interp.m_gpr[inst.rs] + inst.Imm16SE();
  const u32 val = interp.m_gpr[inst.rt];

  interp.CommitPendingLoad();

  if (addr % 4 == 0) {
    if (interp.IsCacheIsolated()) {
      return;
    }
    interp.m_system->WriteMemory32(addr, val);
  } else {
    interp.TriggerException(ExcCode::AdES);
  }
}

ALWAYS_INLINE void Interpreter::SWR(Interpreter& interp,
                                    Instruction inst) noexcept {
  const auto addr = interp.m_gpr[inst.rs] + inst.Imm16SE();
  const auto v = interp.m_gpr[inst.rt];

  const auto cur_mem = interp.m_system->ReadMemory32(addr & ~3);
  const auto shift = 8 * (addr & 3);
  const auto mask = 0xFFFFFFFF << shift;

  const auto new_mem = (cur_mem & ~mask) | (v << shift);

  interp.CommitPendingLoad();

  interp.m_system->WriteMemory32(addr & ~3, new_mem);
}

ALWAYS_INLINE void Interpreter::LWC0(Interpreter& interp,
                                     Instruction /*inst*/) noexcept {
  interp.CommitPendingLoad();
  interp.TriggerException(ExcCode::CpU);
}

ALWAYS_INLINE void Interpreter::LWC1(Interpreter& interp,
                                     Instruction /*inst*/) noexcept {
  interp.CommitPendingLoad();
  interp.TriggerException(ExcCode::CpU);
}

ALWAYS_INLINE void Interpreter::LWC2(Interpreter& interp,
                                     Instruction inst) noexcept {
  interp.CommitPendingLoad();
  spdlog::error("Interpreter: {} unhandled GTE LWC {:08x}", __func__,
                inst.bits);
  std::abort();
}

ALWAYS_INLINE void Interpreter::LWC3(Interpreter& interp,
                                     Instruction /*inst*/) noexcept {
  interp.CommitPendingLoad();
  interp.TriggerException(ExcCode::CpU);
}

ALWAYS_INLINE void Interpreter::SWC0(Interpreter& interp,
                                     Instruction /*inst*/) noexcept {
  interp.CommitPendingLoad();
  interp.TriggerException(ExcCode::CpU);
}

ALWAYS_INLINE void Interpreter::SWC1(Interpreter& interp,
                                     Instruction /*inst*/) noexcept {
  interp.CommitPendingLoad();
  interp.TriggerException(ExcCode::CpU);
}

ALWAYS_INLINE void Interpreter::SWC2(Interpreter& interp,
                                     Instruction inst) noexcept {
  interp.CommitPendingLoad();
  spdlog::error("Interpreter: {} unhandled GTE SWC {:08x}", __func__,
                inst.bits);
  std::abort();
}

ALWAYS_INLINE void Interpreter::SWC3(Interpreter& interp,
                                     Instruction /*inst*/) noexcept {
  interp.CommitPendingLoad();
  interp.TriggerException(ExcCode::CpU);
}

ALWAYS_INLINE void Interpreter::SLL(Interpreter& interp,
                                    Instruction inst) noexcept {
  const auto v = interp.m_gpr[inst.rt] << inst.shift;

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, v);
}

ALWAYS_INLINE void Interpreter::SRL(Interpreter& interp,
                                    Instruction inst) noexcept {
  const auto v = interp.m_gpr[inst.rt] >> inst.shift;

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, v);
}

ALWAYS_INLINE void Interpreter::SRA(Interpreter& interp,
                                    Instruction inst) noexcept {
  const auto v = static_cast<s32>(interp.m_gpr[inst.rt]) >> inst.shift;

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, static_cast<u32>(v));
}

ALWAYS_INLINE void Interpreter::SLLV(Interpreter& interp,
                                     Instruction inst) noexcept {
  const auto v = interp.m_gpr[inst.rt] << (interp.m_gpr[inst.rs] & 0x1F);

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, v);
}

ALWAYS_INLINE void Interpreter::SRLV(Interpreter& interp,
                                     Instruction inst) noexcept {
  const auto v = interp.m_gpr[inst.rt] >> (interp.m_gpr[inst.rs] & 0x1F);

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, v);
}

ALWAYS_INLINE void Interpreter::SRAV(Interpreter& interp,
                                     Instruction inst) noexcept {
  const auto s = interp.m_gpr[inst.rs];
  const auto t = interp.m_gpr[inst.rt];
  const auto v = static_cast<s32>(t) >> (s & 0x1F);

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, static_cast<u32>(v));
}

ALWAYS_INLINE void Interpreter::JR(Interpreter& interp,
                                   Instruction inst) noexcept {
  const auto s = interp.m_gpr[inst.rs];

  interp.CommitPendingLoad();

  interp.m_next_pc = s;
}

ALWAYS_INLINE void Interpreter::JALR(Interpreter& interp,
                                     Instruction inst) noexcept {
  const auto s = interp.m_gpr[inst.rs];

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, interp.m_next_pc);
  interp.m_next_pc = s;
}

ALWAYS_INLINE void Interpreter::SYSCALL(Interpreter& interp,
                                        Instruction /*inst*/) noexcept {
  interp.CommitPendingLoad();
  interp.TriggerException(ExcCode::Sys);
}

ALWAYS_INLINE void Interpreter::BREAK(Interpreter& interp,
                                      Instruction /*inst*/) noexcept {
  interp.CommitPendingLoad();
  interp.TriggerException(ExcCode::Bp);
}

ALWAYS_INLINE void Interpreter::MFHI(Interpreter& interp,
                                     Instruction inst) noexcept {
  const auto hi = interp.m_hi;

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, hi);
}

ALWAYS_INLINE void Interpreter::MTHI(Interpreter& interp,
                                     Instruction inst) noexcept {
  interp.m_hi = interp.m_gpr[inst.rs];
  interp.CommitPendingLoad();
}

ALWAYS_INLINE void Interpreter::MFLO(Interpreter& interp,
                                     Instruction inst) noexcept {
  const auto lo = interp.m_lo;

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, lo);
}

ALWAYS_INLINE void Interpreter::MTLO(Interpreter& interp,
                                     Instruction inst) noexcept {
  interp.m_lo = interp.m_gpr[inst.rs];
  interp.CommitPendingLoad();
}

ALWAYS_INLINE void Interpreter::MULT(Interpreter& interp,
                                     Instruction inst) noexcept {
  const s64 a = static_cast<s64>(static_cast<s32>(interp.m_gpr[inst.rs]));
  const s64 b = static_cast<s64>(static_cast<s32>(interp.m_gpr[inst.rt]));
  const u64 v = static_cast<u64>(a * b);

  interp.CommitPendingLoad();

  interp.m_hi = static_cast<u32>(v >> 32);
  interp.m_lo = static_cast<u32>(v);
}

ALWAYS_INLINE void Interpreter::MULTU(Interpreter& interp,
                                      Instruction inst) noexcept {
  const u64 a = static_cast<u64>(interp.m_gpr[inst.rs]);
  const u64 b = static_cast<u64>(interp.m_gpr[inst.rt]);
  const u64 v = a * b;

  interp.CommitPendingLoad();

  interp.m_hi = static_cast<u32>(v >> 32);
  interp.m_lo = static_cast<u32>(v);
}

ALWAYS_INLINE void Interpreter::DIV(Interpreter& interp,
                                    Instruction inst) noexcept {
  const s32 n = static_cast<s32>(interp.m_gpr[inst.rs]);
  const s32 d = static_cast<s32>(interp.m_gpr[inst.rt]);

  interp.CommitPendingLoad();

  if (d == 0) {
    interp.m_hi = static_cast<u32>(n);
    interp.m_lo = (n >= 0) ? 0xFFFFFFFF : 1;
  } else if ((static_cast<u32>(n) == 0x80000000 && d == -1)) {
    interp.m_hi = 0;
    interp.m_lo = 0x80000000;
  } else [[likely]] {
    interp.m_hi = static_cast<u32>(n % d);
    interp.m_lo = static_cast<u32>(n / d);
  }
}

ALWAYS_INLINE void Interpreter::DIVU(Interpreter& interp,
                                     Instruction inst) noexcept {
  const u32 n = interp.m_gpr[inst.rs];
  const u32 d = interp.m_gpr[inst.rt];

  interp.CommitPendingLoad();

  if (d == 0) {
    interp.m_hi = n;
    interp.m_lo = 0xFFFFFFFF;
  } else [[likely]] {
    interp.m_hi = n % d;
    interp.m_lo = n / d;
  }
}

ALWAYS_INLINE void Interpreter::ADD(Interpreter& interp,
                                    Instruction inst) noexcept {
  const s32 s = static_cast<s32>(interp.m_gpr[inst.rs]);
  const s32 t = static_cast<s32>(interp.m_gpr[inst.rt]);
  const s32 v = s + t;

  interp.CommitPendingLoad();

  if (HasAddOverflowed(s, t, v)) {
    interp.TriggerException(ExcCode::Ovf);
  } else {
    interp.SetGPR(inst.rd, static_cast<u32>(v));
  }
}

ALWAYS_INLINE void Interpreter::ADDU(Interpreter& interp,
                                     Instruction inst) noexcept {
  const auto s = interp.m_gpr[inst.rs];
  const auto t = interp.m_gpr[inst.rt];

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, s + t);
}

ALWAYS_INLINE void Interpreter::SUB(Interpreter& interp,
                                    Instruction inst) noexcept {
  const s32 s = static_cast<s32>(interp.m_gpr[inst.rs]);
  const s32 t = static_cast<s32>(interp.m_gpr[inst.rt]);
  const s32 v = s - t;

  interp.CommitPendingLoad();

  if (HasSubOverflowed(s, t, v)) {
    interp.TriggerException(ExcCode::Ovf);
  } else {
    interp.SetGPR(inst.rd, static_cast<u32>(v));
  }
}

ALWAYS_INLINE void Interpreter::SUBU(Interpreter& interp,
                                     Instruction inst) noexcept {
  const auto s = interp.m_gpr[inst.rs];
  const auto t = interp.m_gpr[inst.rt];

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, s - t);
}

ALWAYS_INLINE void Interpreter::AND(Interpreter& interp,
                                    Instruction inst) noexcept {
  const auto s = interp.m_gpr[inst.rs];
  const auto t = interp.m_gpr[inst.rt];

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, s & t);
}

ALWAYS_INLINE void Interpreter::OR(Interpreter& interp,
                                   Instruction inst) noexcept {
  const auto s = interp.m_gpr[inst.rs];
  const auto t = interp.m_gpr[inst.rt];

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, s | t);
}

ALWAYS_INLINE void Interpreter::XOR(Interpreter& interp,
                                    Instruction inst) noexcept {
  const auto s = interp.m_gpr[inst.rs];
  const auto t = interp.m_gpr[inst.rt];

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, s ^ t);
}

ALWAYS_INLINE void Interpreter::NOR(Interpreter& interp,
                                    Instruction inst) noexcept {
  const auto s = interp.m_gpr[inst.rs];
  const auto t = interp.m_gpr[inst.rt];

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, ~(s | t));
}

ALWAYS_INLINE void Interpreter::SLT(Interpreter& interp,
                                    Instruction inst) noexcept {
  const auto s = static_cast<s32>(interp.m_gpr[inst.rs]);
  const auto t = static_cast<s32>(interp.m_gpr[inst.rt]);

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, static_cast<u32>(s < t));
}

ALWAYS_INLINE void Interpreter::SLTU(Interpreter& interp,
                                     Instruction inst) noexcept {
  const auto s = interp.m_gpr[inst.rs];
  const auto t = interp.m_gpr[inst.rt];

  interp.CommitPendingLoad();

  interp.SetGPR(inst.rd, static_cast<u32>(s < t));
}

} // namespace Core::MIPS
