#include "cpu.h"

static inline u32 field_rs(u32 inst) { return (inst >> 21) & 31; }

static inline u32 field_rt(u32 inst) { return (inst >> 16) & 31; }

static inline u32 field_rd(u32 inst) { return (inst >> 11) & 31; }

static inline u32 field_sa(u32 inst) { return (inst >> 6) & 31; }

static inline u32 field_imm(u32 inst) { return inst & 0xFFFF; }

static inline u32 field_imm_se(u32 inst) { return (u32)(s32)(s16)field_imm(inst); }

static inline u32 get_gpr(Cpu* cpu, u32 index) { return cpu->gpr[index]; }

static inline void set_gpr(Cpu* cpu, u32 index, u32 value) {
    if (index != 0) {
        cpu->gpr[index] = value;
    }
}

static void take_exception(Cpu* cpu, u32 code, u32 badvaddr) {
    bool delay = cpu->in_delay_slot;
    u32 epc = delay ? cpu->current_pc - 4 : cpu->current_pc;

    u32 cause = cpu->cop0[COP0_CAUSE];
    cause = (cause & ~0x7Cu) | (code << 2);
    if (delay) {
        cause |= CAUSE_BD;
    } else {
        cause &= ~CAUSE_BD;
    }
    cpu->cop0[COP0_CAUSE] = cause;
    cpu->cop0[COP0_EPC] = epc;

    if (code == EXC_ADEL || code == EXC_ADES) {
        cpu->cop0[COP0_BADVADDR] = badvaddr;
    }

    u32 sr = cpu->cop0[COP0_SR];
    u32 mode = (sr & 0x30u) | ((sr & 0x0Fu) << 2);
    cpu->cop0[COP0_SR] = (sr & ~0x3Fu) | mode;

    cpu->pc = CPU_EXCEPTION_VECTOR;
    cpu->next_pc = CPU_EXCEPTION_VECTOR + 4;
    cpu->in_delay_slot = false;
    cpu->delay_next = false;
    cpu->pending_load.valid = false;
    cpu->exception_taken = true;
}

static void check_interrupt(Cpu* cpu) {
    u32 sr = cpu->cop0[COP0_SR];
    u32 cause = cpu->cop0[COP0_CAUSE];
    if ((sr & SR_IEC) && (sr & CAUSE_IP2) && (cause & CAUSE_IP2)) {
        take_exception(cpu, EXC_INT, 0);
    }
}

static void branch_set(Cpu* cpu, u32 target, bool take) {
    cpu->delay_next = true;
    if (take) {
        cpu->next_pc = target;
    }
}

static u32 branch_target(Cpu* cpu, u32 inst) {
    return cpu->current_pc + 4 + (field_imm_se(inst) << 2);
}

static bool load_mem(Cpu* cpu, Bus* bus, u32 addr, u32 width, bool sign, u32* out) {
    if (width == 2 && (addr & 1u)) {
        take_exception(cpu, EXC_ADEL, addr);
        return false;
    }
    if (width == 4 && (addr & 3u)) {
        take_exception(cpu, EXC_ADEL, addr);
        return false;
    }

    bus->fault = false;
    u32 value = 0;
    switch (width) {
    case 1:
        value = bus_read8(bus, addr);
        break;
    case 2:
        value = bus_read16(bus, addr);
        break;
    case 4:
        value = bus_read32(bus, addr);
        break;
    default:
        break;
    }

    if (bus->fault) {
        take_exception(cpu, EXC_DBE, addr);
        return false;
    }

    if (sign) {
        if (width == 1) {
            value = (u32)(s32)(s8)value;
        } else if (width == 2) {
            value = (u32)(s32)(s16)value;
        }
    }

    *out = value;
    return true;
}

static bool store_mem(Cpu* cpu, Bus* bus, u32 addr, u32 width, u32 value) {
    if (width == 2 && (addr & 1u)) {
        take_exception(cpu, EXC_ADES, addr);
        return false;
    }
    if (width == 4 && (addr & 3u)) {
        take_exception(cpu, EXC_ADES, addr);
        return false;
    }

    if ((cpu->cop0[COP0_SR] & SR_ISC) != 0) {
        return true;
    }

    bus->fault = false;
    switch (width) {
    case 1:
        bus_write8(bus, addr, value);
        break;
    case 2:
        bus_write16(bus, addr, value);
        break;
    case 4:
        bus_write32(bus, addr, value);
        break;
    default:
        break;
    }

    if (bus->fault) {
        take_exception(cpu, EXC_DBE, addr);
        return false;
    }
    return true;
}

static void queue_load(Cpu* cpu, u32 reg, u32 value) {
    cpu->pending_load.reg = reg;
    cpu->pending_load.value = value;
    cpu->pending_load.valid = true;
}

static void op_illegal(Cpu* cpu, Bus*, u32) { take_exception(cpu, EXC_RI, 0); }

// SPECIAL

static void sp_sll(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rd(inst), get_gpr(cpu, field_rt(inst)) << field_sa(inst));
}

static void sp_srl(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rd(inst), get_gpr(cpu, field_rt(inst)) >> field_sa(inst));
}

static void sp_sra(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rd(inst), (u32)((s32)get_gpr(cpu, field_rt(inst)) >> field_sa(inst)));
}

static void sp_sllv(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rd(inst),
            get_gpr(cpu, field_rt(inst)) << (get_gpr(cpu, field_rs(inst)) & 31));
}

static void sp_srlv(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rd(inst),
            get_gpr(cpu, field_rt(inst)) >> (get_gpr(cpu, field_rs(inst)) & 31));
}

static void sp_srav(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rd(inst),
            (u32)((s32)get_gpr(cpu, field_rt(inst)) >> (get_gpr(cpu, field_rs(inst)) & 31)));
}

static void sp_jr(Cpu* cpu, Bus*, u32 inst) { branch_set(cpu, get_gpr(cpu, field_rs(inst)), true); }

static void sp_jalr(Cpu* cpu, Bus*, u32 inst) {
    u32 target = get_gpr(cpu, field_rs(inst));
    set_gpr(cpu, field_rd(inst), cpu->current_pc + 8);
    branch_set(cpu, target, true);
}

static void sp_syscall(Cpu* cpu, Bus*, u32) { take_exception(cpu, EXC_SYS, 0); }

static void sp_break(Cpu* cpu, Bus*, u32) { take_exception(cpu, EXC_BP, 0); }

static void sp_mfhi(Cpu* cpu, Bus*, u32 inst) { set_gpr(cpu, field_rd(inst), cpu->hi); }

static void sp_mthi(Cpu* cpu, Bus*, u32 inst) { cpu->hi = get_gpr(cpu, field_rs(inst)); }

static void sp_mflo(Cpu* cpu, Bus*, u32 inst) { set_gpr(cpu, field_rd(inst), cpu->lo); }

static void sp_mtlo(Cpu* cpu, Bus*, u32 inst) { cpu->lo = get_gpr(cpu, field_rs(inst)); }

static void sp_mult(Cpu* cpu, Bus*, u32 inst) {
    s64 value = (s64)(s32)get_gpr(cpu, field_rs(inst)) * (s64)(s32)get_gpr(cpu, field_rt(inst));
    u64 bits = (u64)value;
    cpu->lo = (u32)bits;
    cpu->hi = (u32)(bits >> 32);
}

static void sp_multu(Cpu* cpu, Bus*, u32 inst) {
    u64 value = (u64)get_gpr(cpu, field_rs(inst)) * (u64)get_gpr(cpu, field_rt(inst));
    cpu->lo = (u32)value;
    cpu->hi = (u32)(value >> 32);
}

static void sp_div(Cpu* cpu, Bus*, u32 inst) {
    s32 numerator = (s32)get_gpr(cpu, field_rs(inst));
    s32 denominator = (s32)get_gpr(cpu, field_rt(inst));
    if (denominator == 0) {
        cpu->lo = numerator < 0 ? 1u : 0xFFFFFFFFu;
        cpu->hi = (u32)numerator;
    } else if (numerator == (s32)0x80000000 && denominator == -1) {
        cpu->lo = 0x80000000u;
        cpu->hi = 0;
    } else {
        cpu->lo = (u32)(numerator / denominator);
        cpu->hi = (u32)(numerator % denominator);
    }
}

static void sp_divu(Cpu* cpu, Bus*, u32 inst) {
    u32 numerator = get_gpr(cpu, field_rs(inst));
    u32 denominator = get_gpr(cpu, field_rt(inst));
    if (denominator == 0) {
        cpu->lo = 0xFFFFFFFFu;
        cpu->hi = numerator;
    } else {
        cpu->lo = numerator / denominator;
        cpu->hi = numerator % denominator;
    }
}

static void sp_add(Cpu* cpu, Bus*, u32 inst) {
    s64 value = (s64)(s32)get_gpr(cpu, field_rs(inst)) + (s64)(s32)get_gpr(cpu, field_rt(inst));
    if (value > 0x7FFFFFFFll || value < -0x80000000ll) {
        take_exception(cpu, EXC_OVF, 0);
        return;
    }
    set_gpr(cpu, field_rd(inst), (u32)value);
}

static void sp_addu(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rd(inst), get_gpr(cpu, field_rs(inst)) + get_gpr(cpu, field_rt(inst)));
}

static void sp_sub(Cpu* cpu, Bus*, u32 inst) {
    s64 value = (s64)(s32)get_gpr(cpu, field_rs(inst)) - (s64)(s32)get_gpr(cpu, field_rt(inst));
    if (value > 0x7FFFFFFFll || value < -0x80000000ll) {
        take_exception(cpu, EXC_OVF, 0);
        return;
    }
    set_gpr(cpu, field_rd(inst), (u32)value);
}

static void sp_subu(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rd(inst), get_gpr(cpu, field_rs(inst)) - get_gpr(cpu, field_rt(inst)));
}

static void sp_and(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rd(inst), get_gpr(cpu, field_rs(inst)) & get_gpr(cpu, field_rt(inst)));
}

static void sp_or(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rd(inst), get_gpr(cpu, field_rs(inst)) | get_gpr(cpu, field_rt(inst)));
}

static void sp_xor(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rd(inst), get_gpr(cpu, field_rs(inst)) ^ get_gpr(cpu, field_rt(inst)));
}

static void sp_nor(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rd(inst), ~(get_gpr(cpu, field_rs(inst)) | get_gpr(cpu, field_rt(inst))));
}

static void sp_slt(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rd(inst),
            (s32)get_gpr(cpu, field_rs(inst)) < (s32)get_gpr(cpu, field_rt(inst)) ? 1u : 0u);
}

static void sp_sltu(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rd(inst),
            get_gpr(cpu, field_rs(inst)) < get_gpr(cpu, field_rt(inst)) ? 1u : 0u);
}

using CpuOp = void (*)(Cpu*, Bus*, u32);

static CpuOp const SPECIAL[64] = {
    sp_sll,  nullptr, sp_srl,     sp_sra,   sp_sllv, nullptr,  sp_srlv, sp_srav, sp_jr,   sp_jalr,
    nullptr, nullptr, sp_syscall, sp_break, nullptr, nullptr,  sp_mfhi, sp_mthi, sp_mflo, sp_mtlo,
    nullptr, nullptr, nullptr,    nullptr,  sp_mult, sp_multu, sp_div,  sp_divu, nullptr, nullptr,
    nullptr, nullptr, sp_add,     sp_addu,  sp_sub,  sp_subu,  sp_and,  sp_or,   sp_xor,  sp_nor,
    nullptr, nullptr, sp_slt,     sp_sltu,  nullptr, nullptr,  nullptr, nullptr, nullptr, nullptr,
    nullptr, nullptr, nullptr,    nullptr,  nullptr, nullptr,  nullptr, nullptr, nullptr, nullptr,
    nullptr, nullptr, nullptr,    nullptr,
};

static void op_special(Cpu* cpu, Bus* bus, u32 inst) {
    CpuOp op = SPECIAL[inst & 0x3F];
    if (op) {
        op(cpu, bus, inst);
    } else {
        op_illegal(cpu, bus, inst);
    }
}

// Branches and jumps

static void op_j(Cpu* cpu, Bus*, u32 inst) {
    u32 target = ((cpu->current_pc + 4) & 0xF0000000u) | ((inst & 0x03FFFFFFu) << 2);
    branch_set(cpu, target, true);
}

static void op_jal(Cpu* cpu, Bus*, u32 inst) {
    u32 target = ((cpu->current_pc + 4) & 0xF0000000u) | ((inst & 0x03FFFFFFu) << 2);
    set_gpr(cpu, 31, cpu->current_pc + 8);
    branch_set(cpu, target, true);
}

static void op_beq(Cpu* cpu, Bus*, u32 inst) {
    bool take = get_gpr(cpu, field_rs(inst)) == get_gpr(cpu, field_rt(inst));
    branch_set(cpu, branch_target(cpu, inst), take);
}

static void op_bne(Cpu* cpu, Bus*, u32 inst) {
    bool take = get_gpr(cpu, field_rs(inst)) != get_gpr(cpu, field_rt(inst));
    branch_set(cpu, branch_target(cpu, inst), take);
}

static void ri_bltz(Cpu* cpu, Bus*, u32 inst) {
    branch_set(cpu, branch_target(cpu, inst), (s32)get_gpr(cpu, field_rs(inst)) < 0);
}

static void ri_bgez(Cpu* cpu, Bus*, u32 inst) {
    branch_set(cpu, branch_target(cpu, inst), (s32)get_gpr(cpu, field_rs(inst)) >= 0);
}

static void ri_bltzal(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, 31, cpu->current_pc + 8);
    branch_set(cpu, branch_target(cpu, inst), (s32)get_gpr(cpu, field_rs(inst)) < 0);
}

static void ri_bgezal(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, 31, cpu->current_pc + 8);
    branch_set(cpu, branch_target(cpu, inst), (s32)get_gpr(cpu, field_rs(inst)) >= 0);
}

static CpuOp const REGIMM[32] = {
    ri_bltz,   ri_bgez,   nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
    nullptr,   nullptr,   nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
    ri_bltzal, ri_bgezal, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
    nullptr,   nullptr,   nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
};

static void op_regimm(Cpu* cpu, Bus* bus, u32 inst) {
    CpuOp op = REGIMM[field_rt(inst)];
    if (op) {
        op(cpu, bus, inst);
    } else {
        op_illegal(cpu, bus, inst);
    }
}

static void op_blez(Cpu* cpu, Bus*, u32 inst) {
    branch_set(cpu, branch_target(cpu, inst), (s32)get_gpr(cpu, field_rs(inst)) <= 0);
}

static void op_bgtz(Cpu* cpu, Bus*, u32 inst) {
    branch_set(cpu, branch_target(cpu, inst), (s32)get_gpr(cpu, field_rs(inst)) > 0);
}

// Immediate

static void op_addi(Cpu* cpu, Bus*, u32 inst) {
    s64 value = (s64)(s32)get_gpr(cpu, field_rs(inst)) + (s64)(s32)field_imm_se(inst);
    if (value > 0x7FFFFFFFll || value < -0x80000000ll) {
        take_exception(cpu, EXC_OVF, 0);
        return;
    }
    set_gpr(cpu, field_rt(inst), (u32)value);
}

static void op_addiu(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rt(inst), get_gpr(cpu, field_rs(inst)) + field_imm_se(inst));
}

static void op_slti(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rt(inst),
            (s32)get_gpr(cpu, field_rs(inst)) < (s32)field_imm_se(inst) ? 1u : 0u);
}

static void op_sltiu(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rt(inst), get_gpr(cpu, field_rs(inst)) < field_imm_se(inst) ? 1u : 0u);
}

static void op_andi(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rt(inst), get_gpr(cpu, field_rs(inst)) & field_imm(inst));
}

static void op_ori(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rt(inst), get_gpr(cpu, field_rs(inst)) | field_imm(inst));
}

static void op_xori(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rt(inst), get_gpr(cpu, field_rs(inst)) ^ field_imm(inst));
}

static void op_lui(Cpu* cpu, Bus*, u32 inst) {
    set_gpr(cpu, field_rt(inst), field_imm(inst) << 16);
}

// Loads

static void op_lb(Cpu* cpu, Bus* bus, u32 inst) {
    u32 addr = get_gpr(cpu, field_rs(inst)) + field_imm_se(inst);
    u32 value = 0;
    if (load_mem(cpu, bus, addr, 1, true, &value)) {
        queue_load(cpu, field_rt(inst), value);
    }
}

static void op_lh(Cpu* cpu, Bus* bus, u32 inst) {
    u32 addr = get_gpr(cpu, field_rs(inst)) + field_imm_se(inst);
    u32 value = 0;
    if (load_mem(cpu, bus, addr, 2, true, &value)) {
        queue_load(cpu, field_rt(inst), value);
    }
}

static void op_lw(Cpu* cpu, Bus* bus, u32 inst) {
    u32 addr = get_gpr(cpu, field_rs(inst)) + field_imm_se(inst);
    u32 value = 0;
    if (load_mem(cpu, bus, addr, 4, false, &value)) {
        queue_load(cpu, field_rt(inst), value);
    }
}

static void op_lbu(Cpu* cpu, Bus* bus, u32 inst) {
    u32 addr = get_gpr(cpu, field_rs(inst)) + field_imm_se(inst);
    u32 value = 0;
    if (load_mem(cpu, bus, addr, 1, false, &value)) {
        queue_load(cpu, field_rt(inst), value);
    }
}

static void op_lhu(Cpu* cpu, Bus* bus, u32 inst) {
    u32 addr = get_gpr(cpu, field_rs(inst)) + field_imm_se(inst);
    u32 value = 0;
    if (load_mem(cpu, bus, addr, 2, false, &value)) {
        queue_load(cpu, field_rt(inst), value);
    }
}

static void op_lwl(Cpu* cpu, Bus* bus, u32 inst) {
    u32 addr = get_gpr(cpu, field_rs(inst)) + field_imm_se(inst);
    u32 aligned = addr & ~3u;
    bus->fault = false;
    u32 word = bus_read32(bus, aligned);
    if (bus->fault) {
        take_exception(cpu, EXC_DBE, addr);
        return;
    }
    u32 shift = (addr & 3u) * 8;
    u32 mask = 0x00FFFFFFu >> shift;
    u32 existing = (cpu->previous_load.valid && cpu->previous_load.reg == field_rt(inst))
                       ? cpu->previous_load.value
                       : get_gpr(cpu, field_rt(inst));
    u32 value = (existing & mask) | (word << (24 - shift));
    queue_load(cpu, field_rt(inst), value);
}

static void op_lwr(Cpu* cpu, Bus* bus, u32 inst) {
    u32 addr = get_gpr(cpu, field_rs(inst)) + field_imm_se(inst);
    u32 aligned = addr & ~3u;
    bus->fault = false;
    u32 word = bus_read32(bus, aligned);
    if (bus->fault) {
        take_exception(cpu, EXC_DBE, addr);
        return;
    }
    u32 shift = (addr & 3u) * 8;
    u32 mask = 0xFFFFFF00u << (24 - shift);
    u32 existing = (cpu->previous_load.valid && cpu->previous_load.reg == field_rt(inst))
                       ? cpu->previous_load.value
                       : get_gpr(cpu, field_rt(inst));
    u32 value = (existing & mask) | (word >> shift);
    queue_load(cpu, field_rt(inst), value);
}

// Stores

static void op_sb(Cpu* cpu, Bus* bus, u32 inst) {
    u32 addr = get_gpr(cpu, field_rs(inst)) + field_imm_se(inst);
    store_mem(cpu, bus, addr, 1, get_gpr(cpu, field_rt(inst)));
}

static void op_sh(Cpu* cpu, Bus* bus, u32 inst) {
    u32 addr = get_gpr(cpu, field_rs(inst)) + field_imm_se(inst);
    store_mem(cpu, bus, addr, 2, get_gpr(cpu, field_rt(inst)));
}

static void op_sw(Cpu* cpu, Bus* bus, u32 inst) {
    u32 addr = get_gpr(cpu, field_rs(inst)) + field_imm_se(inst);
    store_mem(cpu, bus, addr, 4, get_gpr(cpu, field_rt(inst)));
}

static void op_swl(Cpu* cpu, Bus* bus, u32 inst) {
    u32 addr = get_gpr(cpu, field_rs(inst)) + field_imm_se(inst);
    u32 aligned = addr & ~3u;
    bus->fault = false;
    u32 word = bus_read32(bus, aligned);
    if (bus->fault) {
        take_exception(cpu, EXC_DBE, addr);
        return;
    }
    u32 shift = (addr & 3u) * 8;
    u32 mem_mask = 0xFFFFFF00u << shift;
    u32 new_word = (word & mem_mask) | (get_gpr(cpu, field_rt(inst)) >> (24 - shift));
    store_mem(cpu, bus, aligned, 4, new_word);
}

static void op_swr(Cpu* cpu, Bus* bus, u32 inst) {
    u32 addr = get_gpr(cpu, field_rs(inst)) + field_imm_se(inst);
    u32 aligned = addr & ~3u;
    bus->fault = false;
    u32 word = bus_read32(bus, aligned);
    if (bus->fault) {
        take_exception(cpu, EXC_DBE, addr);
        return;
    }
    u32 shift = (addr & 3u) * 8;
    u32 mem_mask = 0x00FFFFFFu >> (24 - shift);
    u32 new_word = (word & mem_mask) | (get_gpr(cpu, field_rt(inst)) << shift);
    store_mem(cpu, bus, aligned, 4, new_word);
}

// Coprocessors

static bool cop_enabled(Cpu* cpu, u32 index) {
    u32 bit = SR_CU0 << index;
    return (cpu->cop0[COP0_SR] & bit) != 0;
}

static void op_cop0(Cpu* cpu, Bus*, u32 inst) {
    u32 rs = field_rs(inst);
    u32 rt = field_rt(inst);
    u32 rd = field_rd(inst);
    switch (rs) {
    case 0:
        set_gpr(cpu, rt, cpu->cop0[rd]);
        break;
    case 4:
        cpu->cop0[rd] = get_gpr(cpu, rt);
        break;
    case 16:
        if ((inst & 0x3F) == 0x10) {
            u32 sr = cpu->cop0[COP0_SR];
            cpu->cop0[COP0_SR] = (sr & ~0x0Fu) | ((sr >> 2) & 0x0Fu);
        } else {
            take_exception(cpu, EXC_RI, 0);
        }
        break;
    default:
        // The PS1 leaves unimplemented COP0 encodings as no-ops.
        break;
    }
}

static void cop_move(Cpu* cpu, u32 index, u32 inst, bool to_cop) {
    if (!cop_enabled(cpu, index)) {
        take_exception(cpu, EXC_CPU, 0);
        return;
    }
    u32 rt = field_rt(inst);
    u32 rd = field_rd(inst);
    if (to_cop) {
        if (index == 2) {
            cpu->cop2[rd] = get_gpr(cpu, rt);
        }
    } else {
        set_gpr(cpu, rt, index == 2 ? cpu->cop2[rd] : 0);
    }
}

static void op_cop1(Cpu* cpu, Bus*, u32 inst) {
    u32 rs = field_rs(inst);
    if (!cop_enabled(cpu, 1)) {
        take_exception(cpu, EXC_CPU, 0);
        return;
    }
    if (rs == 0) {
        set_gpr(cpu, field_rt(inst), 0);
    }
}

static void op_cop2(Cpu* cpu, Bus*, u32 inst) {
    u32 rs = field_rs(inst);
    if (!cop_enabled(cpu, 2)) {
        take_exception(cpu, EXC_CPU, 0);
        return;
    }
    if (rs == 0) {
        cop_move(cpu, 2, inst, false);
    } else if (rs == 4) {
        cop_move(cpu, 2, inst, true);
    }
}

static void op_cop3(Cpu* cpu, Bus*, u32 inst) {
    u32 rs = field_rs(inst);
    if (!cop_enabled(cpu, 3)) {
        take_exception(cpu, EXC_CPU, 0);
        return;
    }
    if (rs == 0) {
        set_gpr(cpu, field_rt(inst), 0);
    }
}

static void op_lwc(Cpu* cpu, Bus*, u32 inst, u32 index) {
    if (!cop_enabled(cpu, index)) {
        take_exception(cpu, EXC_CPU, 0);
        return;
    }
    (void)inst;
}

static void op_swc(Cpu* cpu, Bus*, u32 inst, u32 index) {
    if (!cop_enabled(cpu, index)) {
        take_exception(cpu, EXC_CPU, 0);
        return;
    }
    (void)inst;
}

static void op_lwc0(Cpu* c, Bus* b, u32 i) { op_lwc(c, b, i, 0); }
static void op_lwc1(Cpu* c, Bus* b, u32 i) { op_lwc(c, b, i, 1); }
static void op_lwc2(Cpu* c, Bus* b, u32 i) { op_lwc(c, b, i, 2); }
static void op_lwc3(Cpu* c, Bus* b, u32 i) { op_lwc(c, b, i, 3); }
static void op_swc0(Cpu* c, Bus* b, u32 i) { op_swc(c, b, i, 0); }
static void op_swc1(Cpu* c, Bus* b, u32 i) { op_swc(c, b, i, 1); }
static void op_swc2(Cpu* c, Bus* b, u32 i) { op_swc(c, b, i, 2); }
static void op_swc3(Cpu* c, Bus* b, u32 i) { op_swc(c, b, i, 3); }

static CpuOp const PRIMARY[64] = {
    op_special, op_regimm, op_j,    op_jal,  op_beq,  op_bne,  op_blez, op_bgtz, op_addi, op_addiu,
    op_slti,    op_sltiu,  op_andi, op_ori,  op_xori, op_lui,  op_cop0, op_cop1, op_cop2, op_cop3,
    nullptr,    nullptr,   nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
    nullptr,    nullptr,   op_lb,   op_lh,   op_lwl,  op_lw,   op_lbu,  op_lhu,  op_lwr,  nullptr,
    op_sb,      op_sh,     op_swl,  op_sw,   op_swr,  nullptr, nullptr, nullptr, op_lwc0, op_lwc1,
    op_lwc2,    op_lwc3,   nullptr, nullptr, nullptr, nullptr, op_swc0, op_swc1, op_swc2, op_swc3,
    nullptr,    nullptr,   nullptr, nullptr,
};

static void execute(Cpu* cpu, Bus* bus, u32 inst) {
    u32 opcode = inst >> 26;
    CpuOp op = PRIMARY[opcode];
    if (op) {
        op(cpu, bus, inst);
    } else {
        op_illegal(cpu, bus, inst);
    }
}

void cpu_reset(Cpu* cpu) {
    CHECK(cpu);
    mem_zero(cpu, (iz)sizeof(*cpu));
    cpu->pc = CPU_RESET_PC;
    cpu->next_pc = CPU_RESET_PC + 4;
    cpu->current_pc = CPU_RESET_PC;
}

u32 cpu_step(Cpu* cpu, Bus* bus) {
    CHECK(cpu);
    CHECK(bus);

    u32 fetch_pc = cpu->pc;
    cpu->current_pc = fetch_pc;
    cpu->exception_taken = false;
    cpu->in_delay_slot = cpu->delay_next;
    cpu->delay_next = false;

    check_interrupt(cpu);
    if (cpu->exception_taken) {
        return fetch_pc;
    }

    if ((fetch_pc & 3u) != 0) {
        take_exception(cpu, EXC_ADEL, fetch_pc);
        return fetch_pc;
    }

    if (!bus_is_fetchable(bus, fetch_pc)) {
        take_exception(cpu, EXC_IBE, fetch_pc);
        return fetch_pc;
    }

    bus->fault = false;
    u32 inst = bus_read32(bus, fetch_pc);
    if (bus->fault) {
        take_exception(cpu, EXC_IBE, fetch_pc);
        return fetch_pc;
    }

    PendingLoad previous = cpu->pending_load;
    cpu->pending_load.valid = false;
    cpu->previous_load = previous;

    cpu->pc = cpu->next_pc;
    cpu->next_pc = cpu->pc + 4;

    execute(cpu, bus, inst);

    if (!cpu->exception_taken && previous.valid) {
        set_gpr(cpu, previous.reg, previous.value);
    }
    cpu->previous_load.valid = false;
    set_gpr(cpu, 0, 0);
    return fetch_pc;
}
