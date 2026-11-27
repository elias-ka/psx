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

#if defined(_WIN32)
inline constexpr u32 JIT_FRAME_SIZE = 56; // 32 shadow, 8 store arg, 8 start cycles, 8 alignment
inline constexpr u32 JIT_START_CYCLES_OFFSET = 40;
#else
inline constexpr u32 JIT_FRAME_SIZE = 24;
inline constexpr u32 JIT_START_CYCLES_OFFSET = 0;
#endif

// Per-machine executable spans. `cpu_run_until` retires the whole list when
// the bus code generation changes; other machines' code is untouched.
inline constexpr u32 JIT_MAX_SPANS = 8192;

struct JitContext {
    void* spans[JIT_MAX_SPANS];
    u32 span_count;
    u64 compile_count;
};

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

// Integer loads and stores. With a guest window, RAM and BIOS accesses go
// straight to `[r12 + rax]`; without one, the phase-3 software RAM path stays.
// Everything else, including a misaligned access and a BIOS store, goes to the
// C handler so faults and device side effects keep the interpreter's order.
// ps1_docs/system/memorymap.md
static void emit_direct_load(x86::Assembler& a, u32 width, bool sign) {
    x86::Mem mem = x86::ptr(x86::r12, x86::rax);
    mem.set_size(width);
    if (width <= 2) {
        if (sign) {
            a.movsx(x86::eax, mem);
        } else {
            a.movzx(x86::eax, mem);
        }
    } else {
        a.mov(x86::eax, mem);
    }
}

static void emit_direct_store(x86::Assembler& a, CachedOp const* op, u32 width) {
    a.mov(x86::ecx, x86::dword_ptr(x86::rbx, op->rt * 4));
    x86::Mem mem = x86::ptr(x86::r12, x86::rax);
    mem.set_size(width);
    if (width == 1) {
        a.mov(mem, x86::cl);
    } else if (width == 2) {
        a.mov(mem, x86::cx);
    } else {
        a.mov(mem, x86::ecx);
    }
}

// The checked BIOS data cost changes with COM_DELAY, so read it at run time.
static void emit_bios_data_cost(x86::Assembler& a) {
    a.movzx(x86::ecx, x86::byte_ptr(x86::rbp, offsetof(Bus, bios_cycles)));
    a.dec(x86::ecx);
    a.add(x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)), x86::rcx);
}

static void emit_load_commit(x86::Assembler& a, CachedOp const* op) {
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

void emit_memory(x86::Assembler& a, Bus const* bus, CachedOp const* op,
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
    bool const fastmem = bus->fastmem_base != nullptr;
    u32 const bios_span =
        bus->bios_mirror_enabled ? (BUS_BIOS_MIRROR_END - BUS_BIOS_BASE) : BUS_BIOS_SIZE;

    // A zero base register makes the address a compile-time constant. Ask the
    // bus once; this is the only path that can skip a range check entirely.
    if (fastmem && op->rs == 0) {
        u32 addr = (u32)op->aux;
        if (bus_can_fastmem(bus, addr, width, is_store)) {
            a.mov(x86::eax, asmjit::imm(addr));
            if (is_store) {
                emit_direct_store(a, op, width);
            } else {
                emit_direct_load(a, width, sign);
                if ((addr & 0x1FFFFFFFu) < bus->ram_mirror_size) {
                    a.add(x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)), asmjit::imm(6));
                } else {
                    emit_bios_data_cost(a);
                }
                emit_load_commit(a, op);
            }
            return;
        }
    }

    asmjit::Label slow = a.new_label();
    asmjit::Label done = a.new_label();
    asmjit::Label commit;
    if (!is_store) {
        commit = a.new_label();
    }

    a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
    a.add(x86::eax, asmjit::imm(op->aux));

    if (fastmem) {
        asmjit::Label segment_ok = a.new_label();
        asmjit::Label ram_fast = a.new_label();
        asmjit::Label bios_fast = a.new_label();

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
        if (width != 1) {
            a.test(x86::eax, asmjit::imm(width - 1));
            a.jnz(slow);
        }
        a.cmp(x86::edx, asmjit::imm(bus->ram_mirror_size));
        a.jb(ram_fast);
        if (!is_store) {
            a.cmp(x86::edx, asmjit::imm(BUS_BIOS_BASE));
            a.jb(slow);
            a.cmp(x86::edx, asmjit::imm(BUS_BIOS_BASE + bios_span));
            a.jb(bios_fast);
        }
        a.jmp(slow);

        a.bind(ram_fast);
        if (is_store) {
            emit_direct_store(a, op, width);
            a.jmp(done);
        } else {
            emit_direct_load(a, width, sign);
            // RAM data cost is 7 cycles; the fetch is already counted.
            a.add(x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)), asmjit::imm(6));
            a.jmp(commit);
        }

        if (!is_store) {
            a.bind(bios_fast);
            emit_direct_load(a, width, sign);
            emit_bios_data_cost(a);
            a.jmp(commit);
        }
    } else {
        asmjit::Label segment_ok = a.new_label();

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
        a.cmp(x86::edx, asmjit::imm(bus->ram_mirror_size));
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
        emit_load_commit(a, op);
    }
    a.bind(done);
}

void emit_inline(x86::Assembler& a, Bus const* bus, CachedOp const* op, u32 pc,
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
        emit_memory(a, bus, op, epilogue);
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

// Resolves the next compiled block for the tail jump. The generated code has
// already checked the device boundary, deadline, and pending interrupt; this
// path handles the watch list, fetch eligibility, cache lookup, and the hot
// threshold fallback.
static void* cpu_jit_chain(Cpu* cpu, Bus* bus, CodeCache* cache) {
    DCHECK(cpu);
    DCHECK(bus);
    DCHECK(cache);
    if (cache->jit == nullptr || cache->paranoid) {
        return nullptr;
    }
    if (cpu->exception_taken || bus->immediate) {
        return nullptr;
    }
    if (cpu->in_delay_slot || cpu->next_pc != cpu->pc + 4) {
        return nullptr;
    }
    if (!bus_fetch_is_ram(bus, cpu->pc)) {
        return nullptr;
    }

    CachedBlock* block =
        code_cache_lookup(cache, bus, cpu->pc, cache->jit_watch_pc, cache->jit_watch_count);
    if (block == nullptr || block->jit_entry == nullptr) {
        return nullptr;
    }
    return block->jit_entry;
}

void emit_block(x86::Assembler& a, Bus const* bus, CachedBlock const* block) {
    asmjit::Label return_block = a.new_label();
    asmjit::Label no_irq = a.new_label();

    a.push(x86::rbx);
    a.push(x86::rbp);
    a.push(x86::r12);
    a.push(x86::r13);
    a.push(x86::r14);
    a.push(x86::r15);
    a.sub(x86::rsp, JIT_FRAME_SIZE);

#if defined(_WIN32)
    a.mov(x86::rbx, x86::rcx);
    a.mov(x86::rbp, x86::rdx);
    a.mov(x86::r15, x86::r8);
    a.mov(x86::rax, x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)));
    a.mov(x86::qword_ptr(x86::rsp, JIT_START_CYCLES_OFFSET), x86::rax);
    a.mov(x86::r13, x86::r9);
#else
    a.mov(x86::rbx, x86::rdi);
    a.mov(x86::rbp, x86::rsi);
    a.mov(x86::r15, x86::rdx);
    a.mov(x86::rax, x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)));
    a.mov(x86::qword_ptr(x86::rsp, JIT_START_CYCLES_OFFSET), x86::rax);
    a.mov(x86::r13, x86::rcx);
#endif

    a.mov(x86::r12,
          asmjit::imm((uint64_t)(uintptr_t)(bus->fastmem_base ? bus->fastmem_base : bus->ram)));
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
            emit_inline(a, bus, op, pc, return_block);
            a.jmp(done);
            a.bind(fallback);
            emit_helper_call(a, i);
            a.test(x86::al, x86::al);
            a.jnz(return_block);
            a.bind(done);
        } else if (inlinable) {
            emit_inline(a, bus, op, pc, return_block);
        } else {
            emit_helper_call(a, i);
            a.test(x86::al, x86::al);
            a.jnz(return_block);
        }
    }

    // Normal block end: stop at a device boundary, deadline, or pending
    // interrupt, otherwise tail-jump into the next compiled block.
    a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, in_delay_slot)), asmjit::imm(0));
    a.cmp(x86::byte_ptr(x86::rbx, offsetof(Cpu, exception_taken)), asmjit::imm(0));
    a.jne(return_block);
    a.cmp(x86::byte_ptr(x86::rbp, offsetof(Bus, immediate)), asmjit::imm(0));
    a.jne(return_block);
    a.cmp(x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)), x86::r13);
    a.jae(return_block);

    a.mov(x86::eax, x86::dword_ptr(x86::rbx, offsetof(Cpu, cop0) + COP0_SR * 4));
    a.test(x86::eax, asmjit::imm(SR_IEC));
    a.jz(no_irq);
    a.mov(x86::edx, x86::dword_ptr(x86::rbx, offsetof(Cpu, cop0) + COP0_CAUSE * 4));
    a.mov(x86::ecx, x86::eax);
    a.and_(x86::ecx, asmjit::imm((u32)(CAUSE_IP0 | CAUSE_IP1 | CAUSE_IP2)));
    a.test(x86::ecx, x86::edx);
    a.jne(return_block);
    a.bind(no_irq);

    a.test(x86::r15, x86::r15);
    a.jz(return_block);
#if defined(_WIN32)
    a.mov(x86::rcx, x86::rbx);
    a.mov(x86::rdx, x86::rbp);
    a.mov(x86::r8, x86::r15);
#else
    a.mov(x86::rdi, x86::rbx);
    a.mov(x86::rsi, x86::rbp);
    a.mov(x86::rdx, x86::r15);
#endif
    a.mov(x86::rax, asmjit::imm((uint64_t)(uintptr_t)&cpu_jit_chain));
    a.call(x86::rax);
    a.test(x86::rax, x86::rax);
    a.jz(return_block);

#if defined(_WIN32)
    a.mov(x86::rcx, x86::rbx);
    a.mov(x86::rdx, x86::rbp);
    a.mov(x86::r8, x86::r15);
    a.mov(x86::r9, x86::r13);
#else
    a.mov(x86::rdi, x86::rbx);
    a.mov(x86::rsi, x86::rbp);
    a.mov(x86::rdx, x86::r15);
    a.mov(x86::rcx, x86::r13);
#endif
    a.add(x86::rsp, JIT_FRAME_SIZE);
    a.pop(x86::r15);
    a.pop(x86::r14);
    a.pop(x86::r13);
    a.pop(x86::r12);
    a.pop(x86::rbp);
    a.pop(x86::rbx);
    a.jmp(x86::rax);

    a.bind(return_block);
    a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, in_delay_slot)), asmjit::imm(0));
    a.mov(x86::rax, x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)));
    a.sub(x86::rax, x86::qword_ptr(x86::rsp, JIT_START_CYCLES_OFFSET));
    a.add(x86::rsp, JIT_FRAME_SIZE);
    a.pop(x86::r15);
    a.pop(x86::r14);
    a.pop(x86::r13);
    a.pop(x86::r12);
    a.pop(x86::rbp);
    a.pop(x86::rbx);
    a.ret();
}

} // namespace

static void* jit_compile(void* ctx, Bus* bus, CachedBlock* block) {
    DCHECK(bus);
    JitContext* jit = (JitContext*)ctx;
    DCHECK(jit);
    asmjit::JitRuntime& runtime = jit_runtime();

    asmjit::CodeHolder code;
    asmjit::Error err = code.init(runtime.environment(), runtime.cpu_features());
    if (err != asmjit::Error::kOk) {
        std::println(stderr, "jit: code.init failed: {}", (u32)err);
        return nullptr;
    }

    x86::Assembler a(&code);
    emit_block(a, bus, block);
    err = a.finalize();
    if (err != asmjit::Error::kOk) {
        std::println(stderr, "jit: assembler failed: {}", (u32)err);
        return nullptr;
    }
    err = code.flatten();
    if (err != asmjit::Error::kOk) {
        std::println(stderr, "jit: code.flatten failed: {}", (u32)err);
        return nullptr;
    }

    asmjit::JitAllocator::Span span;
    err = runtime.allocator().alloc(asmjit::Out<asmjit::JitAllocator::Span>(span),
                                    code.code_size());
    if (err != asmjit::Error::kOk) {
        std::println(stderr, "jit: span alloc failed: {}", (u32)err);
        return nullptr;
    }

    err = code.relocate_to_base((uint64_t)(uintptr_t)span.rx());
    if (err != asmjit::Error::kOk) {
        runtime.allocator().release(span.rx());
        std::println(stderr, "jit: relocate failed: {}", (u32)err);
        return nullptr;
    }

    err = runtime.allocator().write(span, [&](asmjit::JitAllocator::Span& out) {
        if (out.rw() == nullptr) {
            return asmjit::Error::kInvalidState;
        }
        return code.copy_flattened_data(out.rw(), code.code_size());
    });
    if (err != asmjit::Error::kOk) {
        runtime.allocator().release(span.rx());
        std::println(stderr, "jit: span write failed: {}", (u32)err);
        return nullptr;
    }

    if (jit->span_count >= JIT_MAX_SPANS) {
        runtime.allocator().release(span.rx());
        return nullptr;
    }
    jit->spans[jit->span_count++] = span.rx();
    jit->compile_count++;
    return span.rx();
}

static void jit_flush(void* ctx) {
    JitContext* jit = (JitContext*)ctx;
    if (jit == nullptr) {
        return;
    }
    for (u32 i = 0; i < jit->span_count; i++) {
        jit_runtime().allocator().release(jit->spans[i]);
    }
    jit->span_count = 0;
}

bool jit_host_supported() { return asmjit::Environment::host().is_arch_x64(); }

u64 jit_compile_count(JitBackend* jit) {
    if (jit == nullptr || jit->ctx == nullptr) {
        return 0;
    }
    return ((JitContext*)jit->ctx)->compile_count;
}

JitBackend* jit_create(Arena* arena) {
    CHECK(arena);
    JitContext* ctx = push_struct(arena, JitContext);
    ctx->span_count = 0;
    ctx->compile_count = 0;

    JitBackend* jit = push_struct(arena, JitBackend);
    jit->ctx = ctx;
    jit->compile = jit_compile;
    jit->flush = jit_flush;
    return jit;
}
