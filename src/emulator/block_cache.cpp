#include "block_cache.h"

#include "bus.h"
#include "cpu.h"

static bool watch_contains(u32 const* watch_pc, iz watch_count, u32 addr) {
    for (iz i = 0; i < watch_count; i++) {
        if (watch_pc[i] == addr) {
            return true;
        }
    }
    return false;
}

static void set_writes(CachedOp* op, u32 reg) { op->writes_reg = (u8)reg; }

// Classifies one instruction into a cached op. Operand fields are copied, the
// immediate/target/command is precomputed into `aux`, and the block builder is
// told whether the instruction ends the block.
static void decode_cached_op(Bus* bus, u32 pc, u32 inst, CachedOp* op, bool* control, bool* ends) {
    InstFields f = decode_fields(inst);

    op->aux = 0;
    op->id = (u8)BlockOp::Illegal;
    op->rs = (u8)f.rs;
    op->rt = (u8)f.rt;
    op->rd = (u8)f.rd;
    op->sa = (u8)f.sa;
    op->funct = (u8)f.funct;
    op->writes_reg = 32;
    op->flags = 0;
    op->fetch_cycles = (u8)bus_fetch_cycles(bus, pc);
    op->load_mode = BLOCK_LOAD_DELAYED;
    *control = false;
    *ends = false;

    u32 opcode = inst >> 26;
    switch (opcode) {
    case 0x00:
        switch (f.funct) {
        case 0x00:
            if (inst == 0) {
                op->id = (u8)BlockOp::Nop;
            } else {
                op->id = (u8)BlockOp::Sll;
                set_writes(op, f.rd);
            }
            break;
        case 0x02:
            op->id = (u8)BlockOp::Srl;
            set_writes(op, f.rd);
            break;
        case 0x03:
            op->id = (u8)BlockOp::Sra;
            set_writes(op, f.rd);
            break;
        case 0x04:
            op->id = (u8)BlockOp::Sllv;
            set_writes(op, f.rd);
            break;
        case 0x06:
            op->id = (u8)BlockOp::Srlv;
            set_writes(op, f.rd);
            break;
        case 0x07:
            op->id = (u8)BlockOp::Srav;
            set_writes(op, f.rd);
            break;
        case 0x08:
            op->id = (u8)BlockOp::Jr;
            *control = true;
            break;
        case 0x09:
            op->id = (u8)BlockOp::Jalr;
            set_writes(op, f.rd);
            *control = true;
            break;
        case 0x0C:
            op->id = (u8)BlockOp::Syscall;
            op->flags |= BLOCK_OP_CAN_FAULT;
            break;
        case 0x0D:
            op->id = (u8)BlockOp::Break;
            op->flags |= BLOCK_OP_CAN_FAULT;
            break;
        case 0x10:
            op->id = (u8)BlockOp::Mfhi;
            set_writes(op, f.rd);
            break;
        case 0x11:
            op->id = (u8)BlockOp::Mthi;
            break;
        case 0x12:
            op->id = (u8)BlockOp::Mflo;
            set_writes(op, f.rd);
            break;
        case 0x13:
            op->id = (u8)BlockOp::Mtlo;
            break;
        case 0x18:
            op->id = (u8)BlockOp::Mult;
            break;
        case 0x19:
            op->id = (u8)BlockOp::Multu;
            break;
        case 0x1A:
            op->id = (u8)BlockOp::Div;
            break;
        case 0x1B:
            op->id = (u8)BlockOp::Divu;
            break;
        case 0x20:
            op->id = (u8)BlockOp::Add;
            op->flags |= BLOCK_OP_CAN_FAULT;
            set_writes(op, f.rd);
            break;
        case 0x21:
            op->id = (u8)BlockOp::Addu;
            set_writes(op, f.rd);
            break;
        case 0x22:
            op->id = (u8)BlockOp::Sub;
            op->flags |= BLOCK_OP_CAN_FAULT;
            set_writes(op, f.rd);
            break;
        case 0x23:
            op->id = (u8)BlockOp::Subu;
            set_writes(op, f.rd);
            break;
        case 0x24:
            op->id = (u8)BlockOp::And;
            set_writes(op, f.rd);
            break;
        case 0x25:
            op->id = (u8)BlockOp::Or;
            set_writes(op, f.rd);
            break;
        case 0x26:
            op->id = (u8)BlockOp::Xor;
            set_writes(op, f.rd);
            break;
        case 0x27:
            op->id = (u8)BlockOp::Nor;
            set_writes(op, f.rd);
            break;
        case 0x2A:
            op->id = (u8)BlockOp::Slt;
            set_writes(op, f.rd);
            break;
        case 0x2B:
            op->id = (u8)BlockOp::Sltu;
            set_writes(op, f.rd);
            break;
        default:
            op->flags |= BLOCK_OP_CAN_FAULT;
            break;
        }
        break;

    case 0x01:
        op->id = (u8)BlockOp::Regimm;
        op->aux = pc + 4u + (imm_se(f) << 2);
        if ((f.rt & 0x1Eu) == 0x10u) {
            set_writes(op, 31);
        }
        *control = true;
        break;

    case 0x02:
        op->id = (u8)BlockOp::J;
        op->aux = ((pc + 4u) & 0xF0000000u) | (f.target << 2);
        *control = true;
        break;

    case 0x03:
        op->id = (u8)BlockOp::Jal;
        op->aux = ((pc + 4u) & 0xF0000000u) | (f.target << 2);
        set_writes(op, 31);
        *control = true;
        break;

    case 0x04:
        op->id = (u8)BlockOp::Beq;
        op->aux = pc + 4u + (imm_se(f) << 2);
        *control = true;
        break;

    case 0x05:
        op->id = (u8)BlockOp::Bne;
        op->aux = pc + 4u + (imm_se(f) << 2);
        *control = true;
        break;

    case 0x06:
        op->id = (u8)BlockOp::Blez;
        op->aux = pc + 4u + (imm_se(f) << 2);
        *control = true;
        break;

    case 0x07:
        op->id = (u8)BlockOp::Bgtz;
        op->aux = pc + 4u + (imm_se(f) << 2);
        *control = true;
        break;

    case 0x08:
        op->id = (u8)BlockOp::Addi;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_CAN_FAULT;
        set_writes(op, f.rt);
        break;

    case 0x09:
        op->id = (u8)BlockOp::Addiu;
        op->aux = imm_se(f);
        set_writes(op, f.rt);
        break;

    case 0x0A:
        op->id = (u8)BlockOp::Slti;
        op->aux = imm_se(f);
        set_writes(op, f.rt);
        break;

    case 0x0B:
        op->id = (u8)BlockOp::Sltiu;
        op->aux = imm_se(f);
        set_writes(op, f.rt);
        break;

    case 0x0C:
        op->id = (u8)BlockOp::Andi;
        op->aux = f.imm;
        set_writes(op, f.rt);
        break;

    case 0x0D:
        op->id = (u8)BlockOp::Ori;
        op->aux = f.imm;
        set_writes(op, f.rt);
        break;

    case 0x0E:
        op->id = (u8)BlockOp::Xori;
        op->aux = f.imm;
        set_writes(op, f.rt);
        break;

    case 0x0F:
        op->id = (u8)BlockOp::Lui;
        op->aux = f.imm;
        set_writes(op, f.rt);
        break;

    case 0x10:
        op->id = (u8)BlockOp::Cop0;
        op->flags |= BLOCK_OP_CAN_FAULT;
        if (f.rs == 0) {
            set_writes(op, f.rt);
        }
        // Interrupt-enable changes take effect at the next block.
        if (f.rs == 4 && f.rd == COP0_SR) {
            *ends = true;
        }
        if (f.rs == 16 && f.funct == 0x10) {
            *ends = true;
        }
        break;

    case 0x11:
        op->id = (u8)BlockOp::Cop1;
        op->flags |= BLOCK_OP_CAN_FAULT;
        if (f.rs == 0) {
            set_writes(op, f.rt);
        }
        break;

    case 0x12:
        if (f.rs == 8) {
            op->id = (u8)BlockOp::Bc2;
            op->aux = pc + 4u + (imm_se(f) << 2);
            *control = true;
        } else {
            op->id = (u8)BlockOp::Cop2;
            op->flags |= BLOCK_OP_CAN_FAULT;
            if (f.rs == 0 || f.rs == 2) {
                set_writes(op, f.rt);
                // A GTE register read has the same load-delay behavior as an
                // integer load.
                op->flags |= BLOCK_OP_LOADS;
            }
            if (f.rs >= 16) {
                op->aux =
                    ((f.rs & 0xFu) << 21) | (f.rt << 16) | (f.rd << 11) | (f.sa << 6) | f.funct;
            }
        }
        break;

    case 0x13:
        op->id = (u8)BlockOp::Cop3;
        op->flags |= BLOCK_OP_CAN_FAULT;
        if (f.rs == 0) {
            set_writes(op, f.rt);
        }
        break;

    case 0x20:
        op->id = (u8)BlockOp::Lb;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_LOADS | BLOCK_OP_CAN_FAULT;
        set_writes(op, f.rt);
        break;
    case 0x21:
        op->id = (u8)BlockOp::Lh;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_LOADS | BLOCK_OP_CAN_FAULT;
        set_writes(op, f.rt);
        break;
    case 0x22:
        op->id = (u8)BlockOp::Lwl;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_LOADS | BLOCK_OP_CAN_FAULT;
        set_writes(op, f.rt);
        break;
    case 0x23:
        op->id = (u8)BlockOp::Lw;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_LOADS | BLOCK_OP_CAN_FAULT;
        set_writes(op, f.rt);
        break;
    case 0x24:
        op->id = (u8)BlockOp::Lbu;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_LOADS | BLOCK_OP_CAN_FAULT;
        set_writes(op, f.rt);
        break;
    case 0x25:
        op->id = (u8)BlockOp::Lhu;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_LOADS | BLOCK_OP_CAN_FAULT;
        set_writes(op, f.rt);
        break;
    case 0x26:
        op->id = (u8)BlockOp::Lwr;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_LOADS | BLOCK_OP_CAN_FAULT;
        set_writes(op, f.rt);
        break;

    case 0x28:
        op->id = (u8)BlockOp::Sb;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_STORE | BLOCK_OP_CAN_FAULT;
        break;
    case 0x29:
        op->id = (u8)BlockOp::Sh;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_STORE | BLOCK_OP_CAN_FAULT;
        break;
    case 0x2A:
        op->id = (u8)BlockOp::Swl;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_STORE | BLOCK_OP_CAN_FAULT;
        break;
    case 0x2B:
        op->id = (u8)BlockOp::Sw;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_STORE | BLOCK_OP_CAN_FAULT;
        break;
    case 0x2E:
        op->id = (u8)BlockOp::Swr;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_STORE | BLOCK_OP_CAN_FAULT;
        break;

    case 0x30:
        op->id = (u8)BlockOp::Lwc0;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_CAN_FAULT;
        break;
    case 0x31:
        op->id = (u8)BlockOp::Lwc1;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_CAN_FAULT;
        break;
    case 0x32:
        op->id = (u8)BlockOp::Lwc2;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_CAN_FAULT;
        break;
    case 0x33:
        op->id = (u8)BlockOp::Lwc3;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_CAN_FAULT;
        break;

    case 0x38:
        op->id = (u8)BlockOp::Swc0;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_STORE | BLOCK_OP_CAN_FAULT;
        break;
    case 0x39:
        op->id = (u8)BlockOp::Swc1;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_STORE | BLOCK_OP_CAN_FAULT;
        break;
    case 0x3A:
        op->id = (u8)BlockOp::Swc2;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_STORE | BLOCK_OP_CAN_FAULT;
        break;
    case 0x3B:
        op->id = (u8)BlockOp::Swc3;
        op->aux = imm_se(f);
        op->flags |= BLOCK_OP_STORE | BLOCK_OP_CAN_FAULT;
        break;

    default:
        op->flags |= BLOCK_OP_CAN_FAULT;
        break;
    }

    if (block_op_is_local(op->id)) {
        op->flags |= BLOCK_OP_LOCAL;
    }
}

static bool op_queues_load(CachedOp const* op) {
    switch ((BlockOp)op->id) {
    case BlockOp::Lb:
    case BlockOp::Lh:
    case BlockOp::Lwl:
    case BlockOp::Lw:
    case BlockOp::Lbu:
    case BlockOp::Lhu:
    case BlockOp::Lwr:
        return true;
    case BlockOp::Cop2:
        return op->rs == 0 || op->rs == 2;
    default:
        return false;
    }
}

// Whether the successor reads `reg` as an operand. Used to decide whether a
// load's result can commit immediately, must stay delayed for the next
// instruction, or is overwritten before being read.
static bool op_reads_reg(CachedOp const* op, u32 reg) {
    if (reg >= 32) {
        return false;
    }
    switch ((BlockOp)op->id) {
    case BlockOp::Nop:
    case BlockOp::Illegal:
    case BlockOp::J:
    case BlockOp::Jal:
    case BlockOp::Syscall:
    case BlockOp::Break:
    case BlockOp::Mfhi:
    case BlockOp::Mflo:
    case BlockOp::Lui:
    case BlockOp::Bc2:
    case BlockOp::Cop1:
    case BlockOp::Cop3:
    case BlockOp::Lwc0:
    case BlockOp::Lwc1:
    case BlockOp::Lwc3:
    case BlockOp::Swc0:
    case BlockOp::Swc1:
    case BlockOp::Swc3:
        return false;

    case BlockOp::Sll:
    case BlockOp::Srl:
    case BlockOp::Sra:
        return reg == op->rt;
    case BlockOp::Sllv:
    case BlockOp::Srlv:
    case BlockOp::Srav:
        return reg == op->rt || reg == op->rs;
    case BlockOp::Jr:
    case BlockOp::Jalr:
    case BlockOp::Mthi:
    case BlockOp::Mtlo:
    case BlockOp::Regimm:
    case BlockOp::Blez:
    case BlockOp::Bgtz:
    case BlockOp::Addi:
    case BlockOp::Addiu:
    case BlockOp::Slti:
    case BlockOp::Sltiu:
    case BlockOp::Andi:
    case BlockOp::Ori:
    case BlockOp::Xori:
        return reg == op->rs;
    case BlockOp::Mult:
    case BlockOp::Multu:
    case BlockOp::Div:
    case BlockOp::Divu:
    case BlockOp::Add:
    case BlockOp::Addu:
    case BlockOp::Sub:
    case BlockOp::Subu:
    case BlockOp::And:
    case BlockOp::Or:
    case BlockOp::Xor:
    case BlockOp::Nor:
    case BlockOp::Slt:
    case BlockOp::Sltu:
    case BlockOp::Beq:
    case BlockOp::Bne:
        return reg == op->rs || reg == op->rt;

    case BlockOp::Cop0:
        return op->rs == 4 && reg == op->rt;
    case BlockOp::Cop2:
        return (op->rs == 4 || op->rs == 6) && reg == op->rt;

    case BlockOp::Lb:
    case BlockOp::Lh:
    case BlockOp::Lw:
    case BlockOp::Lbu:
    case BlockOp::Lhu:
        return reg == op->rs;
    case BlockOp::Lwl:
    case BlockOp::Lwr:
        // The merge base reads the destination as well as the address.
        return reg == op->rs || reg == op->rt;
    case BlockOp::Sb:
    case BlockOp::Sh:
    case BlockOp::Sw:
    case BlockOp::Swl:
    case BlockOp::Swr:
        return reg == op->rs || reg == op->rt;
    case BlockOp::Lwc2:
    case BlockOp::Swc2:
        return reg == op->rs;
    }
    return false;
}

static CachedBlock* code_cache_build(CodeCache* cache, Bus* bus, u32 pc, u32 const* watch_pc,
                                     iz watch_count) {
    CachedBlock* block = &cache->blocks[(pc >> 2) & (BLOCK_CACHE_BLOCKS - 1)];
    if (block->jit_span_rx != nullptr && cache->jit != nullptr &&
        cache->jit->retire != nullptr) {
        cache->jit->retire(cache->jit->ctx, block->jit_span_rx);
    }
    block->jit_span_rx = nullptr;
    block->pc = pc;
    block->generation = bus->code_generation;
    block->map_generation = bus->map_generation;
    block->slot_index = BLOCK_NO_SLOT;
    block->side_exit_count = 0;
    block->trace = cache->trace ? 1 : 0;
    block->count = 0;
    block->jit_entry = nullptr;
    block->jit_chain_entry = nullptr;
    block->jit_next_pc = 0;
    block->jit_next_block = nullptr;
    block->hot = 0;
    block->jit_state = JitState::None;

    u32 addr = pc;
    iz n = 0;
    while (n < BLOCK_MAX_OPS) {
        if (watch_contains(watch_pc, watch_count, addr) || !bus_fetch_is_cacheable(bus, addr)) {
            break;
        }

        bus->fault = false;
        u32 inst = bus_fetch32(bus, addr);
        if (bus->fault) {
            bus->fault = false;
            break;
        }

        CachedOp op{};
        bool control = false;
        bool ends = false;
        decode_cached_op(bus, addr, inst, &op, &control, &ends);
        block->ops[n] = op;
        block->words[n] = inst;
        n++;

        if (ends) {
            break;
        }
        if (!control) {
            addr += 4;
            continue;
        }

        // Reserve room for the delay slot. If it is not fetchable, stop before
        // the branch instead of building a block the runner cannot complete.
        if (n >= BLOCK_MAX_OPS) {
            n--;
            break;
        }
        u32 slot_addr = addr + 4;
        if (watch_contains(watch_pc, watch_count, slot_addr) ||
            !bus_fetch_is_cacheable(bus, slot_addr)) {
            n--;
            break;
        }

        bus->fault = false;
        u32 slot_inst = bus_fetch32(bus, slot_addr);
        if (bus->fault) {
            bus->fault = false;
            n--;
            break;
        }

        CachedOp slot{};
        bool slot_control = false;
        bool slot_ends = false;
        decode_cached_op(bus, slot_addr, slot_inst, &slot, &slot_control, &slot_ends);
        (void)slot_control;
        (void)slot_ends;
        slot.flags |= BLOCK_OP_DELAY_SLOT;

        bool const trace_branch = cache->trace && slot_inst == 0 && n + 1 < BLOCK_MAX_OPS &&
                                  block->side_exit_count < 4 &&
                                  (op.id == (u8)BlockOp::Beq || op.id == (u8)BlockOp::Bne ||
                                   op.id == (u8)BlockOp::Blez || op.id == (u8)BlockOp::Bgtz) &&
                                  op.aux != slot_addr + 4;
        if (trace_branch) {
            slot.flags |= BLOCK_OP_SIDE_EXIT;
        }

        block->ops[n] = slot;
        block->words[n] = slot_inst;
        n++;
        if (trace_branch) {
            block->side_exit_count++;
            addr = slot_addr + 4;
            continue;
        }
        block->slot_index = (u8)(n - 1);
        break;
    }

    // Record the guest registers each op reads. The JIT uses this to decide
    // whether a result is worth keeping in a host register.
    for (iz i = 0; i < n; i++) {
        u32 mask = 0;
        for (u32 reg = 1; reg < 32; reg++) {
            if (op_reads_reg(&block->ops[i], reg)) {
                mask |= 1u << reg;
            }
        }
        block->ops[i].reads = mask;
    }

    // A load whose successor neither reads nor overwrites its destination can
    // commit immediately. A successor that writes the destination cancels the
    // load; a successor that reads it keeps the documented delay.
    for (iz i = 0; i + 1 < n; i++) {
        CachedOp* op = &block->ops[i];
        if (!op_queues_load(op)) {
            continue;
        }
        CachedOp const* next = &block->ops[i + 1];
        if (op_reads_reg(next, op->writes_reg)) {
            op->load_mode = BLOCK_LOAD_DELAYED;
        } else if (next->writes_reg == op->writes_reg) {
            op->load_mode = BLOCK_LOAD_CANCEL;
        } else {
            op->load_mode = BLOCK_LOAD_IMMEDIATE;
        }
    }

    block->count = (u8)n;
    if (n == 0) {
        return nullptr;
    }
    return block;
}

void code_cache_init(CodeCache* cache, Arena* arena) {
    CHECK(cache);
    CHECK(arena);
    cache->blocks = push_array(arena, CachedBlock, BLOCK_CACHE_BLOCKS);
    cache->block_count = BLOCK_CACHE_BLOCKS;
    cache->paranoid = false;
    cache->enabled = true;
    cache->trace = false;
    cache->no_chain = false;
    cache->jit = nullptr;
    cache->jit_generation = 0;
    cache->jit_map_generation = 0;
    cache->jit_watch_pc = nullptr;
    cache->jit_watch_count = 0;
    cache->stats = nullptr;
}

bool code_cache_words_match(CachedBlock const* block, Bus* bus) {
    for (u8 i = 0; i < block->count; i++) {
        bus->fault = false;
        u32 inst = bus_fetch32(bus, block->pc + 4u * i);
        if (bus->fault || inst != block->words[i]) {
            bus->fault = false;
            return false;
        }
    }
    bus->fault = false;
    return true;
}

CachedBlock* code_cache_lookup(CodeCache* cache, Bus* bus, u32 pc, u32 const* watch_pc,
                               iz watch_count) {
    DCHECK(cache);
    DCHECK(cache->blocks);
    DCHECK(bus);

    CachedBlock* block = &cache->blocks[(pc >> 2) & (BLOCK_CACHE_BLOCKS - 1)];
    if (block->pc == pc && block->map_generation == bus->map_generation && block->count > 0 &&
        block->trace == (cache->trace ? 1 : 0)) {
        bool stale = block->generation != bus->code_generation || cache->paranoid;
        if (!stale) {
            return block;
        }
        if (code_cache_words_match(block, bus)) {
            block->generation = bus->code_generation;
            return block;
        }
        block->count = 0;
    }

    return code_cache_build(cache, bus, pc, watch_pc, watch_count);
}
