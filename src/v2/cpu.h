#pragma once

#include "base.h"
#include "bus.h"
#include "gte.h"

enum : u32 {
    CPU_RESET_PC = 0xBFC00000,
    CPU_EXCEPTION_VECTOR = 0x80000080,
};

enum : u32 {
    EXC_INT = 0,
    EXC_MOD = 1,
    EXC_TLBL = 2,
    EXC_TLBS = 3,
    EXC_ADEL = 4,
    EXC_ADES = 5,
    EXC_IBE = 6,
    EXC_DBE = 7,
    EXC_SYS = 8,
    EXC_BP = 9,
    EXC_RI = 10,
    EXC_CPU = 11,
    EXC_OVF = 12,
};

enum : u32 {
    COP0_BADVADDR = 8,
    COP0_SR = 12,
    COP0_CAUSE = 13,
    COP0_EPC = 14,
};

enum : u32 {
    SR_IEC = 0x00000001,
    SR_ISC = 0x00010000,
    SR_CU0 = 0x10000000,
    SR_CU1 = 0x20000000,
    SR_CU2 = 0x40000000,
    SR_CU3 = 0x80000000,
    CAUSE_BD = 0x80000000,
    CAUSE_IP2 = 0x00000400,
};

struct PendingLoad {
    u32 reg;
    u32 value;
    bool valid;
};

struct Cpu {
    u32 gpr[32];
    u32 cop0[16];
    Gte gte;

    u32 hi;
    u32 lo;
    u32 pc;
    u32 next_pc;
    u32 current_pc;

    bool in_delay_slot;
    bool delay_next;
    bool exception_taken;
    PendingLoad pending_load;
    PendingLoad previous_load;
};

void cpu_reset(Cpu* cpu);
u32 cpu_step(Cpu* cpu, Bus* bus);
