#include "jit.h"

#include "cpu.h"

#include <asmjit/x86.h>

#include <cstddef>
#include <cstdint>
#include <print>

namespace {

namespace x86 = asmjit::x86;

asmjit::JitRuntime& jit_runtime() {
    // Keep a writable alias for the fastmem change's patch slots.
    static asmjit::JitAllocator::CreateParams params = [] {
        asmjit::JitAllocator::CreateParams value{};
        value.options = asmjit::JitAllocatorOptions::kUseDualMapping;
        return value;
    }();
    static asmjit::JitRuntime runtime(&params);
    return runtime;
}

bool can_inline(BlockOp op) {
    switch (op) {
    case BlockOp::Nop:
    case BlockOp::Sll:
    case BlockOp::Srl:
    case BlockOp::Sra:
    case BlockOp::Sllv:
    case BlockOp::Srlv:
    case BlockOp::Srav:
    case BlockOp::Addu:
    case BlockOp::Subu:
    case BlockOp::Addiu:
    case BlockOp::And:
    case BlockOp::Or:
    case BlockOp::Xor:
    case BlockOp::Nor:
    case BlockOp::Slt:
    case BlockOp::Sltu:
    case BlockOp::Slti:
    case BlockOp::Sltiu:
    case BlockOp::Andi:
    case BlockOp::Ori:
    case BlockOp::Xori:
    case BlockOp::Lui:
    case BlockOp::J:
    case BlockOp::Jal:
    case BlockOp::Beq:
    case BlockOp::Bne:
    case BlockOp::Blez:
    case BlockOp::Bgtz:
    case BlockOp::Regimm:
    case BlockOp::Jr:
    case BlockOp::Jalr:
    case BlockOp::Bc2:
    case BlockOp::Lb:
    case BlockOp::Lh:
    case BlockOp::Lw:
    case BlockOp::Lbu:
    case BlockOp::Lhu:
    case BlockOp::Sb:
    case BlockOp::Sh:
    case BlockOp::Sw:
        return true;
    default:
        return false;
    }
}

void store_gpr(x86::Assembler& a, u32 reg) {
    if (reg != 0) {
        a.mov(x86::dword_ptr(x86::rbx, reg * 4), x86::eax);
    }
}

void store_imm_gpr(x86::Assembler& a, u32 reg, u32 value) {
    if (reg != 0) {
        a.mov(x86::dword_ptr(x86::rbx, reg * 4), asmjit::imm(value));
    }
}

// The interpreter's per-op bookkeeping. `pc` is the address of this op;
// `Cpu::pc` follows `next_pc` so a branch delay slot carries the branch target
// rather than the sequential address.
void emit_common(x86::Assembler& a, CachedOp const* op, u32 pc) {
    a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, current_pc)), asmjit::imm(pc));
    a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, exception_taken)), asmjit::imm(0));
    a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, delay_next)), asmjit::imm(0));
    a.mov(x86::eax, x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)));
    a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, pc)), x86::eax);
    a.add(x86::eax, 4);
    a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), x86::eax);
    a.add(x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)),
          asmjit::imm((u64)op->fetch_cycles));
}

// Integer loads and stores. The fast path accepts only KUSEG/KSEG0/KSEG1
// addresses inside the configured RAM mirror; everything else, including a
// misaligned access, goes to the C handler so faults and device side effects
// keep the interpreter's order. ps1_docs/system/memorymap.md
void emit_memory(x86::Assembler& a, CachedOp const* op, u32 ram_mirror_size,
                 asmjit::Label epilogue) {
    BlockOp id = (BlockOp)op->id;
    bool is_store = id == BlockOp::Sb || id == BlockOp::Sh || id == BlockOp::Sw;
    u32 width = 4;
    bool sign = false;
    switch (id) {
    case BlockOp::Lb:
        width = 1;
        sign = true;
        break;
    case BlockOp::Lbu:
        width = 1;
        break;
    case BlockOp::Lh:
        width = 2;
        sign = true;
        break;
    case BlockOp::Lhu:
        width = 2;
        break;
    case BlockOp::Lw:
        width = 4;
        break;
    case BlockOp::Sb:
        width = 1;
        break;
    case BlockOp::Sh:
        width = 2;
        break;
    case BlockOp::Sw:
        width = 4;
        break;
    default:
        NOTREACHED();
        break;
    }
    u32 size_sign = width | (sign ? 8u : 0u);

    asmjit::Label slow = a.new_label();
    asmjit::Label segment_ok = a.new_label();
    asmjit::Label done = a.new_label();
    asmjit::Label commit;
    if (!is_store) {
        commit = a.new_label();
    }

    a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
    a.add(x86::eax, asmjit::imm(op->aux));

    // Valid segments are KUSEG below 512 MiB (top bits 0), KSEG0 (4), and
    // KSEG1 (5). The KUSEG hole and KSEG2 take the checked path, where they
    // fault instead of aliasing address zero.
    a.mov(x86::edx, x86::eax);
    a.shr(x86::edx, 29);
    a.cmp(x86::edx, asmjit::imm(4));
    a.je(segment_ok);
    a.cmp(x86::edx, asmjit::imm(5));
    a.je(segment_ok);
    a.test(x86::edx, x86::edx);
    a.jne(slow);

    a.bind(segment_ok);
    a.mov(x86::edx, x86::eax);
    a.and_(x86::edx, asmjit::imm(0x1FFFFFFFu));
    a.cmp(x86::edx, asmjit::imm(ram_mirror_size));
    a.jae(slow);

    if (width != 1) {
        a.test(x86::eax, asmjit::imm(width - 1));
        a.jnz(slow);
    }

    a.and_(x86::edx, asmjit::imm(BUS_RAM_SIZE - 1));
    if (is_store) {
        a.mov(x86::ecx, x86::dword_ptr(x86::rbx, op->rt * 4));
        if (width == 1) {
            a.mov(x86::byte_ptr(x86::r12, x86::rdx), x86::cl);
        } else if (width == 2) {
            a.mov(x86::word_ptr(x86::r12, x86::rdx), x86::cx);
        } else {
            a.mov(x86::dword_ptr(x86::r12, x86::rdx), x86::ecx);
        }
        a.jmp(done);
    } else {
        if (width == 1) {
            if (sign) {
                a.movsx(x86::eax, x86::byte_ptr(x86::r12, x86::rdx));
            } else {
                a.movzx(x86::eax, x86::byte_ptr(x86::r12, x86::rdx));
            }
        } else if (width == 2) {
            if (sign) {
                a.movsx(x86::eax, x86::word_ptr(x86::r12, x86::rdx));
            } else {
                a.movzx(x86::eax, x86::word_ptr(x86::r12, x86::rdx));
            }
        } else {
            a.mov(x86::eax, x86::dword_ptr(x86::r12, x86::rdx));
        }
        // RAM data cost is 7 cycles; the fetch is already counted.
        a.add(x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)), asmjit::imm(6));
        a.jmp(commit);
    }

    a.bind(slow);
    if (is_store) {
        a.mov(x86::r10d, x86::dword_ptr(x86::rbx, op->rt * 4));
#if defined(_WIN32)
        a.mov(x86::rcx, x86::rbx);
        a.mov(x86::rdx, x86::rbp);
        a.mov(x86::r8d, x86::eax);
        a.mov(x86::r9d, asmjit::imm(size_sign));
        a.mov(x86::dword_ptr(x86::rsp, 32), x86::r10d);
#else
        a.mov(x86::rdi, x86::rbx);
        a.mov(x86::rsi, x86::rbp);
        a.mov(x86::edx, x86::eax);
        a.mov(x86::ecx, asmjit::imm(size_sign));
        a.mov(x86::r8d, x86::r10d);
#endif
        a.mov(x86::rax, asmjit::imm((uint64_t)(uintptr_t)&cpu_jit_store));
        a.call(x86::rax);
        a.test(x86::al, x86::al);
        a.jz(epilogue);
        a.cmp(x86::byte_ptr(x86::rbp, offsetof(Bus, immediate)), asmjit::imm(0));
        a.jne(epilogue);
        a.jmp(done);
    } else {
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, cycles)), asmjit::imm(0));
#if defined(_WIN32)
        a.mov(x86::rcx, x86::rbx);
        a.mov(x86::rdx, x86::rbp);
        a.mov(x86::r8d, x86::eax);
        a.mov(x86::r9d, asmjit::imm(size_sign));
#else
        a.mov(x86::rdi, x86::rbx);
        a.mov(x86::rsi, x86::rbp);
        a.mov(x86::edx, x86::eax);
        a.mov(x86::ecx, asmjit::imm(size_sign));
#endif
        a.mov(x86::rax, asmjit::imm((uint64_t)(uintptr_t)&cpu_jit_load));
        a.call(x86::rax);
        a.mov(x86::edx, x86::dword_ptr(x86::rbx, offsetof(Cpu, cycles)));
        a.add(x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)), x86::rdx);
        a.cmp(x86::byte_ptr(x86::rbx, offsetof(Cpu, exception_taken)), asmjit::imm(0));
        a.jne(epilogue);

        a.bind(commit);
        if (op->load_mode == BLOCK_LOAD_IMMEDIATE) {
            store_gpr(a, op->rt);
        } else if (op->load_mode == BLOCK_LOAD_DELAYED) {
            a.mov(x86::dword_ptr(x86::rbx,
                                 offsetof(Cpu, pending_load) + offsetof(PendingLoad, reg)),
                  asmjit::imm(op->rt));
            a.mov(x86::dword_ptr(x86::rbx,
                                 offsetof(Cpu, pending_load) + offsetof(PendingLoad, value)),
                  x86::eax);
            a.mov(x86::byte_ptr(x86::rbx,
                                offsetof(Cpu, pending_load) + offsetof(PendingLoad, valid)),
                  asmjit::imm(1));
        }
    }
    a.bind(done);
}

void emit_inline(x86::Assembler& a, CachedOp const* op, u32 pc, u32 ram_mirror_size,
                 asmjit::Label epilogue) {
    emit_common(a, op, pc);

    switch ((BlockOp)op->id) {
    case BlockOp::Nop:
        break;
    case BlockOp::Sll:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rt * 4));
        a.shl(x86::eax, asmjit::imm(op->sa));
        store_gpr(a, op->rd);
        break;
    case BlockOp::Srl:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rt * 4));
        a.shr(x86::eax, asmjit::imm(op->sa));
        store_gpr(a, op->rd);
        break;
    case BlockOp::Sra:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rt * 4));
        a.sar(x86::eax, asmjit::imm(op->sa));
        store_gpr(a, op->rd);
        break;
    case BlockOp::Sllv:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rt * 4));
        a.mov(x86::ecx, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.shl(x86::eax, x86::cl);
        store_gpr(a, op->rd);
        break;
    case BlockOp::Srlv:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rt * 4));
        a.mov(x86::ecx, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.shr(x86::eax, x86::cl);
        store_gpr(a, op->rd);
        break;
    case BlockOp::Srav:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rt * 4));
        a.mov(x86::ecx, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.sar(x86::eax, x86::cl);
        store_gpr(a, op->rd);
        break;
    case BlockOp::Addu:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.add(x86::eax, x86::dword_ptr(x86::rbx, op->rt * 4));
        store_gpr(a, op->rd);
        break;
    case BlockOp::Subu:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.sub(x86::eax, x86::dword_ptr(x86::rbx, op->rt * 4));
        store_gpr(a, op->rd);
        break;
    case BlockOp::Addiu:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.add(x86::eax, asmjit::imm(op->aux));
        store_gpr(a, op->rt);
        break;
    case BlockOp::And:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.and_(x86::eax, x86::dword_ptr(x86::rbx, op->rt * 4));
        store_gpr(a, op->rd);
        break;
    case BlockOp::Or:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.or_(x86::eax, x86::dword_ptr(x86::rbx, op->rt * 4));
        store_gpr(a, op->rd);
        break;
    case BlockOp::Xor:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.xor_(x86::eax, x86::dword_ptr(x86::rbx, op->rt * 4));
        store_gpr(a, op->rd);
        break;
    case BlockOp::Nor:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.or_(x86::eax, x86::dword_ptr(x86::rbx, op->rt * 4));
        a.not_(x86::eax);
        store_gpr(a, op->rd);
        break;
    case BlockOp::Slt:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.cmp(x86::eax, x86::dword_ptr(x86::rbx, op->rt * 4));
        a.setl(x86::al);
        a.movzx(x86::eax, x86::al);
        store_gpr(a, op->rd);
        break;
    case BlockOp::Sltu:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.cmp(x86::eax, x86::dword_ptr(x86::rbx, op->rt * 4));
        a.setb(x86::al);
        a.movzx(x86::eax, x86::al);
        store_gpr(a, op->rd);
        break;
    case BlockOp::Slti:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.cmp(x86::eax, asmjit::imm(op->aux));
        a.setl(x86::al);
        a.movzx(x86::eax, x86::al);
        store_gpr(a, op->rt);
        break;
    case BlockOp::Sltiu:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.cmp(x86::eax, asmjit::imm(op->aux));
        a.setb(x86::al);
        a.movzx(x86::eax, x86::al);
        store_gpr(a, op->rt);
        break;
    case BlockOp::Andi:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.and_(x86::eax, asmjit::imm(op->aux));
        store_gpr(a, op->rt);
        break;
    case BlockOp::Ori:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.or_(x86::eax, asmjit::imm(op->aux));
        store_gpr(a, op->rt);
        break;
    case BlockOp::Xori:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.xor_(x86::eax, asmjit::imm(op->aux));
        store_gpr(a, op->rt);
        break;
    case BlockOp::Lui:
        store_imm_gpr(a, op->rt, op->aux << 16);
        break;
    case BlockOp::J:
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), asmjit::imm(op->aux));
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, branch_taken)), asmjit::imm(1));
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, delay_next)), asmjit::imm(1));
        break;
    case BlockOp::Jal:
        store_imm_gpr(a, 31, pc + 8);
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), asmjit::imm(op->aux));
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, branch_taken)), asmjit::imm(1));
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, delay_next)), asmjit::imm(1));
        break;
    case BlockOp::Beq:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.cmp(x86::eax, x86::dword_ptr(x86::rbx, op->rt * 4));
        a.mov(x86::ecx, asmjit::imm(op->aux));
        a.mov(x86::edx, x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)));
        a.cmovne(x86::ecx, x86::edx);
        a.sete(x86::al);
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), x86::ecx);
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, branch_taken)), x86::al);
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, delay_next)), asmjit::imm(1));
        break;
    case BlockOp::Bne:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.cmp(x86::eax, x86::dword_ptr(x86::rbx, op->rt * 4));
        a.mov(x86::ecx, asmjit::imm(op->aux));
        a.mov(x86::edx, x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)));
        a.cmovz(x86::ecx, x86::edx);
        a.setne(x86::al);
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), x86::ecx);
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, branch_taken)), x86::al);
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, delay_next)), asmjit::imm(1));
        break;
    case BlockOp::Blez:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.cmp(x86::eax, asmjit::imm(0));
        a.mov(x86::ecx, asmjit::imm(op->aux));
        a.mov(x86::edx, x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)));
        a.cmovg(x86::ecx, x86::edx);
        a.setle(x86::al);
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), x86::ecx);
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, branch_taken)), x86::al);
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, delay_next)), asmjit::imm(1));
        break;
    case BlockOp::Bgtz:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.cmp(x86::eax, asmjit::imm(0));
        a.mov(x86::ecx, asmjit::imm(op->aux));
        a.mov(x86::edx, x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)));
        a.cmovle(x86::ecx, x86::edx);
        a.setg(x86::al);
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), x86::ecx);
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, branch_taken)), x86::al);
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, delay_next)), asmjit::imm(1));
        break;
    case BlockOp::Regimm:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.test(x86::eax, x86::eax);
        a.sets(x86::al);
        if ((op->rt & 1u) != 0) {
            a.xor_(x86::al, asmjit::imm(1));
        }
        a.movzx(x86::eax, x86::al);
        a.mov(x86::ecx, asmjit::imm(op->aux));
        a.mov(x86::edx, x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)));
        a.test(x86::eax, x86::eax);
        a.cmovz(x86::ecx, x86::edx);
        if (op->writes_reg == 31) {
            store_imm_gpr(a, 31, pc + 8);
        }
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), x86::ecx);
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, branch_taken)), x86::al);
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, delay_next)), asmjit::imm(1));
        break;
    case BlockOp::Jr:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), x86::eax);
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, branch_taken)), asmjit::imm(1));
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, delay_next)), asmjit::imm(1));
        break;
    case BlockOp::Jalr:
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
        store_imm_gpr(a, op->rd, pc + 8);
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), x86::eax);
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, branch_taken)), asmjit::imm(1));
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, delay_next)), asmjit::imm(1));
        break;
    case BlockOp::Bc2: {
        bool take = (op->rt & 1u) == 0;
        if (take) {
            a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), asmjit::imm(op->aux));
        }
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, branch_taken)),
              asmjit::imm(take ? 1 : 0));
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, delay_next)), asmjit::imm(1));
        break;
    }
    case BlockOp::Lb:
    case BlockOp::Lh:
    case BlockOp::Lw:
    case BlockOp::Lbu:
    case BlockOp::Lhu:
    case BlockOp::Sb:
    case BlockOp::Sh:
    case BlockOp::Sw:
        emit_memory(a, op, ram_mirror_size, epilogue);
        break;
    default:
        NOTREACHED();
        break;
    }
}

void emit_helper_call(x86::Assembler& a, u32 index) {
#if defined(_WIN32)
    a.mov(x86::rcx, x86::rbx);
    a.mov(x86::rdx, x86::rbp);
    a.mov(x86::r8, x86::r14);
    a.mov(x86::r9d, asmjit::imm(index));
#else
    a.mov(x86::rdi, x86::rbx);
    a.mov(x86::rsi, x86::rbp);
    a.mov(x86::rdx, x86::r14);
    a.mov(x86::ecx, asmjit::imm(index));
#endif
    a.mov(x86::rax, asmjit::imm((uint64_t)(uintptr_t)&cpu_jit_step_op));
    a.call(x86::rax);
}

void emit_block(x86::Assembler& a, CachedBlock const* block, u32 ram_mirror_size) {
    asmjit::Label epilogue = a.new_label();

    a.push(x86::rbx);
    a.push(x86::rbp);
    a.push(x86::r12);
    a.push(x86::r13);
    a.push(x86::r14);
    a.push(x86::r15);

#if defined(_WIN32)
    a.mov(x86::rbx, x86::rcx);
    a.mov(x86::rbp, x86::rdx);
    a.sub(x86::rsp, 40); // 32-byte shadow space plus alignment
#else
    a.mov(x86::rbx, x86::rdi);
    a.mov(x86::rbp, x86::rsi);
    a.sub(x86::rsp, 8);
#endif

    a.mov(x86::r12, x86::qword_ptr(x86::rbp, offsetof(Bus, ram)));
    a.mov(x86::r13, x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)));
    a.mov(x86::r14, asmjit::imm((uint64_t)(uintptr_t)block));

    for (u32 i = 0; i < block->count; i++) {
        CachedOp const* op = &block->ops[i];
        u32 pc = block->pc + 4 * i;

        bool prev_delayed_load = false;
        if (i > 0) {
            CachedOp const* prev = &block->ops[i - 1];
            prev_delayed_load =
                (prev->flags & BLOCK_OP_LOADS) != 0 && prev->load_mode == BLOCK_LOAD_DELAYED;
        }
        bool inlinable = can_inline((BlockOp)op->id) && !prev_delayed_load;

        if (i == 0 && inlinable) {
            // The first op may have to commit a load left pending by the
            // previous block. Keep the helper as the cold path.
            asmjit::Label fallback = a.new_label();
            asmjit::Label done = a.new_label();
            a.cmp(x86::byte_ptr(x86::rbx,
                                offsetof(Cpu, pending_load) + offsetof(PendingLoad, valid)),
                  asmjit::imm(0));
            a.jne(fallback);
            emit_inline(a, op, pc, ram_mirror_size, epilogue);
            a.jmp(done);
            a.bind(fallback);
            emit_helper_call(a, i);
            a.test(x86::al, x86::al);
            a.jnz(epilogue);
            a.bind(done);
        } else if (inlinable) {
            emit_inline(a, op, pc, ram_mirror_size, epilogue);
        } else {
            emit_helper_call(a, i);
            a.test(x86::al, x86::al);
            a.jnz(epilogue);
        }
    }

    a.bind(epilogue);
    a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, in_delay_slot)), asmjit::imm(0));
    a.mov(x86::rax, x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)));
    a.sub(x86::rax, x86::r13);

#if defined(_WIN32)
    a.add(x86::rsp, 40);
#else
    a.add(x86::rsp, 8);
#endif
    a.pop(x86::r15);
    a.pop(x86::r14);
    a.pop(x86::r13);
    a.pop(x86::r12);
    a.pop(x86::rbp);
    a.pop(x86::rbx);
    a.ret();
}

} // namespace

static void* jit_compile(void*, Bus* bus, CachedBlock* block) {
    DCHECK(bus);
    asmjit::JitRuntime& runtime = jit_runtime();

    asmjit::CodeHolder code;
    asmjit::Error err = code.init(runtime.environment(), runtime.cpu_features());
    if (err != asmjit::Error::kOk) {
        std::println(stderr, "jit: code.init failed: {}", (u32)err);
        return nullptr;
    }

    x86::Assembler a(&code);
    emit_block(a, block, bus->ram_mirror_size);
    err = a.finalize();
    if (err != asmjit::Error::kOk) {
        std::println(stderr, "jit: assembler failed: {}", (u32)err);
        return nullptr;
    }

    void* entry = nullptr;
    err = runtime.add(&entry, &code);
    if (err != asmjit::Error::kOk) {
        std::println(stderr, "jit: runtime.add failed: {}", (u32)err);
        return nullptr;
    }
    return entry;
}

static void jit_flush(void*) {}

bool jit_host_supported() { return asmjit::Environment::host().is_arch_x64(); }

JitBackend* jit_create(Arena* arena) {
    CHECK(arena);
    JitBackend* jit = push_struct(arena, JitBackend);
    jit->ctx = nullptr;
    jit->compile = jit_compile;
    jit->flush = jit_flush;
    return jit;
}
