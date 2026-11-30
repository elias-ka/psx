#include "jit.h"

#include "cpu.h"
#include "guest_window.h"

#include <asmjit/x86.h>

#include <cstddef>
#include <cstdint>
#include <print>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <signal.h>
#include <sys/ucontext.h>
#include <ucontext.h>
#endif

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
inline constexpr u32 JIT_FRAME_SIZE = 48; // 32 shadow, 8 store arg, 8 start cycles
inline constexpr u32 JIT_START_CYCLES_OFFSET = 40;
inline x86::Gp const JIT_CYCLES_REG = x86::rdi;
#else
// SysV keeps the code-cache pointer in the root frame so r15 can carry the
// cycle total across chained blocks.
inline constexpr u32 JIT_FRAME_SIZE = 24;
inline constexpr u32 JIT_START_CYCLES_OFFSET = 0;
inline constexpr u32 JIT_CACHE_STACK_OFFSET = 8;
inline x86::Gp const JIT_CYCLES_REG = x86::r15;
#endif

// Per-machine executable spans. `cpu_run_until` retires the whole list when
// the bus code generation changes; other machines' code is untouched.
inline constexpr u32 JIT_MAX_SPANS = 16384;
inline constexpr u32 JIT_MAX_SITES = 65536;
inline constexpr u32 JIT_MAX_SLOW_PCS = 1024;
inline constexpr u32 JIT_PATCH_SLOT_SIZE = 8;

// One dynamic memory access. The fault handler matches the host PC against
// `access` and patches `slot` to jump to `stub`; the stub redoes the access on
// the checked path and jumps to the op's continuation.
struct JitCallsite {
    u32 access_offset;
    u32 slot_offset;
    u32 stub_offset;
    u32 guest_pc;
    u16 width;
    u8 sign;
    u8 is_write;
    u8 dst;
    u8 load_mode;
    u8 pad[2];
};

struct JitSpan {
    u8* rx;
    u8* rw;
    iz size;
    u32 site_start;
    u32 site_count;
};

struct JitContext {
    JitSpan spans[JIT_MAX_SPANS];
    u32 span_count;
    u64 compile_count;
    u64 patch_count;
    JitCallsite sites[JIT_MAX_SITES];
    u32 site_count;
    u32 slow_pcs[JIT_MAX_SLOW_PCS];
    u32 slow_pc_count;
    bool fault_handler;
};

// The emulation thread currently running compiled code. The process-wide
// handler uses it to reject faults from other threads or from an inactive
// machine. ps1_docs/system/memorymap.md
struct JitFaultState {
    JitContext* jit;
    u8* base;
    iz size;
    bool in_handler;
};

thread_local JitFaultState t_fault;

// Guest PCs that have faulted through the window. A recompiled block emits the
// checked path for these instead of a fresh direct access, so a flush does not
// cause a second fault storm. Cleared when the bus mapping changes.
bool slow_pc_contains(JitContext const* jit, u32 pc) {
    for (u32 i = 0; i < jit->slow_pc_count; i++) {
        if (jit->slow_pcs[i] == pc) {
            return true;
        }
    }
    return false;
}

void slow_pc_mark(JitContext* jit, u32 pc) {
    if (jit->slow_pc_count >= JIT_MAX_SLOW_PCS || slow_pc_contains(jit, pc)) {
        return;
    }
    jit->slow_pcs[jit->slow_pc_count++] = pc;
}

bool can_inline(BlockOp op) {
    switch (op) {    case BlockOp::Nop:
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

// The interpreter's per-op bookkeeping, reduced to the fetch cost. Branch ops
// write `next_pc`; the rest of the pc/exception state is restored once at the
// block boundary. Keeping six bookkeeping stores out of every op is what makes
// the generated code competitive. `openspec/changes/fast-core/design.md`.
void emit_common(x86::Assembler& a, CachedOp const* op, u32 pc) {
    (void)pc;
    if (op->fetch_cycles != 0) {
        a.add(JIT_CYCLES_REG, asmjit::imm((u64)op->fetch_cycles));
    }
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

static u32 emit_direct_store(x86::Assembler& a, CachedOp const* op, u32 width) {
    a.mov(x86::ecx, x86::dword_ptr(x86::rbx, op->rt * 4));
    u32 offset = (u32)a.offset();
    x86::Mem mem = x86::ptr(x86::r12, x86::rax);
    mem.set_size(width);
    if (width == 1) {
        a.mov(mem, x86::cl);
    } else if (width == 2) {
        a.mov(mem, x86::cx);
    } else {
        a.mov(mem, x86::ecx);
    }
    return offset;
}

// The checked BIOS data cost changes with COM_DELAY, so read it at run time.
static void emit_bios_data_cost(x86::Assembler& a) {
    a.movzx(x86::ecx, x86::byte_ptr(x86::rbp, offsetof(Bus, bios_cycles)));
    a.dec(x86::ecx);
    a.add(JIT_CYCLES_REG, x86::rcx);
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

static void emit_stop_state(x86::Assembler& a, CachedOp const* op, u32 pc,
                            asmjit::Label epilogue) {
    if ((op->flags & BLOCK_OP_DELAY_SLOT) != 0) {
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)));
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, pc)), x86::eax);
        a.add(x86::eax, 4);
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), x86::eax);
    } else {
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, pc)), asmjit::imm(pc + 4));
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), asmjit::imm(pc + 8));
    }
    a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, delay_next)), asmjit::imm(0));
    a.jmp(epilogue);
}

// The checked access used by the JIT's slow path and by a patched callsite.
// `continuation` is the op's commit/done label inside the block. The cycle
// total lives in a callee-saved host register; the helper leaves a checked
// load's data cost in Cpu::cycles and this code folds it in exactly once.
static void emit_checked_access(x86::Assembler& a, CachedOp const* op, u32 pc, u32 size_sign,
                                bool is_store, asmjit::Label epilogue, asmjit::Label stop,
                                asmjit::Label continuation) {
    // The C helper raises exceptions against `current_pc`, which the hot path
    // no longer maintains per op.
    a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, current_pc)), asmjit::imm(pc));
    a.mov(x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)), JIT_CYCLES_REG);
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
        a.jne(stop);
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
        a.add(JIT_CYCLES_REG, x86::rdx);
        a.cmp(x86::byte_ptr(x86::rbx, offsetof(Cpu, exception_taken)), asmjit::imm(0));
        a.jne(epilogue);
    }
    a.jmp(continuation);
}

struct JitStub {
    asmjit::Label label;
    asmjit::Label continuation;
    asmjit::Label stop;
    CachedOp const* op;
    u32 guest_pc;
    u32 slot_offset;
    u32 access_offset;
    u32 stub_offset;
    u32 size_sign;
    bool is_store;
};

struct JitEmitState {
    JitStub stubs[BLOCK_MAX_OPS];
    bool inlined[BLOCK_MAX_OPS];
    u32 count;
    u32 chain_offset;
};

static bool op_is_control(BlockOp id) {
    switch (id) {
    case BlockOp::Jr:
    case BlockOp::Jalr:
    case BlockOp::Regimm:
    case BlockOp::J:
    case BlockOp::Jal:
    case BlockOp::Beq:
    case BlockOp::Bne:
    case BlockOp::Blez:
    case BlockOp::Bgtz:
    case BlockOp::Bc2:
        return true;
    default:
        return false;
    }
}

void emit_memory(x86::Assembler& a, Bus const* bus, CachedOp const* op, u32 pc,
                 asmjit::Label epilogue, JitEmitState* emit, bool patch, bool slow_pc) {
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
                    a.add(JIT_CYCLES_REG, asmjit::imm(6));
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
    // A device store is an immediate boundary: the block stops after it, and
    // the architectural pc must still describe the instruction that ran.
    asmjit::Label stop = is_store ? a.new_label() : epilogue;
    if (!is_store) {
        commit = a.new_label();
    }

    a.mov(x86::eax, x86::dword_ptr(x86::rbx, op->rs * 4));
    a.add(x86::eax, asmjit::imm(op->aux));

    if (fastmem && patch && !slow_pc) {
        // RAM is the only region whose cycle cost and side effects are safe to
        // charge inline. Scratch and BIOS take the checked path directly (their
        // costs are 1 and 27/33 cycles). Everything else lets the window guard
        // fault once: the handler patches this slot, and the checked stub then
        // applies the documented I/O or bus-error behavior. The masked filter
        // is intentionally only a hint: a KUSEG-hole or KSEG2 address can pass
        // it, but the direct access uses the full guest address and faults.
        // ps1_docs/system/memorymap.md
        asmjit::Label direct = a.new_label();
        a.mov(x86::edx, x86::eax);
        a.and_(x86::edx, asmjit::imm(0x1FFFFFFFu));
        a.cmp(x86::edx, asmjit::imm(bus->ram_mirror_size));
        a.jb(direct);
        a.cmp(x86::edx, asmjit::imm(BUS_SCRATCH_BASE));
        a.jb(direct);
        a.cmp(x86::edx, asmjit::imm(BUS_SCRATCH_BASE + 0x1000));
        a.jb(slow);
        a.cmp(x86::edx, asmjit::imm(BUS_BIOS_BASE));
        a.jb(direct);
        a.cmp(x86::edx, asmjit::imm(BUS_BIOS_BASE + bios_span));
        a.jb(slow);

        a.bind(direct);
        if (width != 1) {
            a.test(x86::eax, asmjit::imm(width - 1));
            a.jnz(slow);
        }

        // The fault handler patches this slot to a jump to the stub, with rax
        // still holding the guest address. The slot is an inert nop run on the
        // common path; eight bytes hold the five-byte patched jump with room
        // for the next access's alignment.
        u32 slot_offset = (u32)a.offset();
        for (u32 i = 0; i < JIT_PATCH_SLOT_SIZE; i++) {
            a.nop();
        }
        u32 access_offset;
        if (is_store) {
            access_offset = emit_direct_store(a, op, width);
            a.jmp(done);
        } else {
            access_offset = (u32)a.offset();
            emit_direct_load(a, width, sign);
            // RAM data cost is 7 cycles; the fetch is already counted.
            a.add(JIT_CYCLES_REG, asmjit::imm(6));
            a.jmp(commit);
        }

        DCHECK(emit->count < (u32)countof(emit->stubs));
        JitStub& stub = emit->stubs[emit->count++];
        stub = {};
        stub.label = a.new_label();
        stub.continuation = is_store ? done : commit;
        stub.stop = stop;
        stub.op = op;
        stub.guest_pc = pc;
        stub.slot_offset = slot_offset;
        stub.access_offset = access_offset;
        stub.size_sign = size_sign;
        stub.is_store = is_store;

        a.bind(slow);
        emit_checked_access(a, op, pc, size_sign, is_store, epilogue, stop, stub.continuation);
        if (!is_store) {
            a.bind(commit);
            emit_load_commit(a, op);
        }
        a.bind(done);
        if (is_store) {
            asmjit::Label resume = a.new_label();
            a.jmp(resume);
            a.bind(stop);
            emit_stop_state(a, op, pc, epilogue);
            a.bind(resume);
        }
        return;
    }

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
            a.add(JIT_CYCLES_REG, asmjit::imm(6));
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
            a.add(JIT_CYCLES_REG, asmjit::imm(6));
            a.jmp(commit);
        }
    }

    a.bind(slow);
    emit_checked_access(a, op, pc, size_sign, is_store, epilogue, stop,
                        is_store ? done : commit);
    if (!is_store) {
        a.bind(commit);
        emit_load_commit(a, op);
    }
    a.bind(done);
    if (is_store) {
        asmjit::Label resume = a.new_label();
        a.jmp(resume);
        a.bind(stop);
        emit_stop_state(a, op, pc, epilogue);
        a.bind(resume);
    }
}

void emit_inline(x86::Assembler& a, Bus const* bus, CachedOp const* op, u32 pc,
                 asmjit::Label epilogue, JitEmitState* emit, bool patch, bool slow_pc) {
    emit_common(a, op, pc);

    // A conditional branch keeps its fall-through in `next_pc` when not taken.
    // The per-op advance is gone, so restore that value before the branch. A
    // branch in a delay slot inherits the outer target instead.
    if (op_is_control((BlockOp)op->id) && (op->flags & BLOCK_OP_DELAY_SLOT) == 0) {
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), asmjit::imm(pc + 8));
    }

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
        emit_memory(a, bus, op, pc, epilogue, emit, patch, slow_pc);
        break;
    default:
        NOTREACHED();
        break;
    }
}

void emit_helper_call(x86::Assembler& a, u32 index) {
    a.mov(x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)), JIT_CYCLES_REG);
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
    a.mov(JIT_CYCLES_REG, x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)));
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
    if (block == nullptr || block->jit_chain_entry == nullptr) {
        return nullptr;
    }
    return block->jit_chain_entry;
}

void emit_block(x86::Assembler& a, Bus const* bus, CachedBlock const* block,
                JitEmitState* emit, bool patch, JitContext const* jit) {
    emit->count = 0;
    emit->chain_offset = 0;
    asmjit::Label return_block = a.new_label();
    asmjit::Label no_irq = a.new_label();
    asmjit::Label chain_entry = a.new_label();

    a.push(x86::rbx);
    a.push(x86::rbp);
    a.push(x86::r12);
    a.push(x86::r13);
    a.push(x86::r14);
    a.push(x86::r15);
#if defined(_WIN32)
    a.push(x86::rdi);
#endif
    a.sub(x86::rsp, JIT_FRAME_SIZE);

#if defined(_WIN32)
    a.mov(x86::rbx, x86::rcx);
    a.mov(x86::rbp, x86::rdx);
    a.mov(x86::r15, x86::r8);
    a.mov(JIT_CYCLES_REG, x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)));
    a.mov(x86::qword_ptr(x86::rsp, JIT_START_CYCLES_OFFSET), JIT_CYCLES_REG);
    a.mov(x86::r13, x86::r9);
#else
    a.mov(x86::rbx, x86::rdi);
    a.mov(x86::rbp, x86::rsi);
    a.mov(x86::qword_ptr(x86::rsp, JIT_CACHE_STACK_OFFSET), x86::rdx);
    a.mov(JIT_CYCLES_REG, x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)));
    a.mov(x86::qword_ptr(x86::rsp, JIT_START_CYCLES_OFFSET), JIT_CYCLES_REG);
    a.mov(x86::r13, x86::rcx);
#endif

    a.mov(x86::r12,
          asmjit::imm((uint64_t)(uintptr_t)(bus->fastmem_base ? bus->fastmem_base : bus->ram)));
    a.jmp(chain_entry);

    // A chained block reuses the root block's register frame and start-cycle
    // slot; it only installs its own block pointer and clears the transient
    // exception flag that the previous block checked before chaining.
    a.bind(chain_entry);
    emit->chain_offset = (u32)a.offset();
    a.mov(x86::r14, asmjit::imm((uint64_t)(uintptr_t)block));
    a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, exception_taken)), asmjit::imm(0));

    for (u32 i = 0; i < block->count; i++) {
        CachedOp const* op = &block->ops[i];
        u32 pc = block->pc + 4 * i;
        bool slow_pc = slow_pc_contains(jit, pc);

        bool prev_delayed_load = false;
        if (i > 0) {
            CachedOp const* prev = &block->ops[i - 1];
            prev_delayed_load =
                (prev->flags & BLOCK_OP_LOADS) != 0 && prev->load_mode == BLOCK_LOAD_DELAYED;
        }
        bool inlinable = can_inline((BlockOp)op->id) && !prev_delayed_load;
        emit->inlined[i] = inlinable;

        if (i == 0 && inlinable) {
            // The first op may have to commit a load left pending by the
            // previous block. Keep the helper as the cold path.
            asmjit::Label fallback = a.new_label();
            asmjit::Label done = a.new_label();
            a.cmp(x86::byte_ptr(x86::rbx,
                                offsetof(Cpu, pending_load) + offsetof(PendingLoad, valid)),
                  asmjit::imm(0));
            a.jne(fallback);
            emit_inline(a, bus, op, pc, return_block, emit, patch, slow_pc);
            a.jmp(done);
            a.bind(fallback);
            emit_helper_call(a, i);
            a.test(x86::al, x86::al);
            a.jnz(return_block);
            a.bind(done);
        } else if (inlinable) {
            emit_inline(a, bus, op, pc, return_block, emit, patch, slow_pc);
        } else {
            // The helper derives its fetch address from `next_pc`. Ops before it
            // no longer advance that field, so restore it unless a preceding
            // branch already installed the delay-slot target.
            if (i > 0 && !op_is_control((BlockOp)block->ops[i - 1].id)) {
                a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), asmjit::imm(pc + 4));
            }
            emit_helper_call(a, i);
            a.test(x86::al, x86::al);
            a.jnz(return_block);
        }
    }

    // Restore the architectural pc state once per block. The interpreter's
    // `pc` is the address after the last executed op; a branch and its delay
    // slot leave the branch target in `next_pc`, and a helper delay slot has
    // already folded it.
    a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, in_delay_slot)), asmjit::imm(0));
    a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, current_pc)),
          asmjit::imm(block->pc + 4 * (u32)(block->count - 1)));
    bool const has_control = block->slot_index != BLOCK_NO_SLOT;
    bool const last_is_slot = (u32)block->slot_index + 1u == (u32)block->count;
    bool const last_inlined = emit->inlined[block->count - 1];
    if (has_control && last_is_slot && !last_inlined) {
        // The helper advanced pc/next_pc itself.
    } else if (has_control) {
        a.mov(x86::eax, x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)));
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, pc)), x86::eax);
        a.add(x86::eax, 4);
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), x86::eax);
    } else {
        u32 next = block->pc + 4u * (u32)block->count;
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, pc)), asmjit::imm(next));
        a.mov(x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)), asmjit::imm(next + 4));
    }
    if (!op_is_control((BlockOp)block->ops[block->count - 1].id)) {
        a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, delay_next)), asmjit::imm(0));
    }

    // Normal block end: stop at a device boundary, deadline, or pending
    // interrupt, otherwise tail-jump into the next compiled block.
    a.cmp(x86::byte_ptr(x86::rbx, offsetof(Cpu, exception_taken)), asmjit::imm(0));
    a.jne(return_block);
    a.cmp(x86::byte_ptr(x86::rbp, offsetof(Bus, immediate)), asmjit::imm(0));
    a.jne(return_block);
    a.cmp(JIT_CYCLES_REG, x86::r13);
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

    // A delay-slot entry or a non-linear successor is reserved for the
    // single-step path. The runner performs these checks between blocks; the
    // chain repeats them so the generated successor is always eligible.
    a.cmp(x86::byte_ptr(x86::rbx, offsetof(Cpu, in_delay_slot)), asmjit::imm(0));
    a.jne(return_block);
    a.cmp(x86::byte_ptr(x86::rbx, offsetof(Cpu, delay_next)), asmjit::imm(0));
    a.jne(return_block);
    a.mov(x86::eax, x86::dword_ptr(x86::rbx, offsetof(Cpu, pc)));
    a.mov(x86::edx, x86::dword_ptr(x86::rbx, offsetof(Cpu, next_pc)));
    a.lea(x86::ecx, x86::dword_ptr(x86::rax, 4));
    a.cmp(x86::edx, x86::ecx);
    a.jne(return_block);

    asmjit::Label slow_chain = a.new_label();
    asmjit::Label enter_next = a.new_label();
#if defined(_WIN32)
    a.mov(x86::r10, x86::r15);
#else
    a.mov(x86::r10, x86::qword_ptr(x86::rsp, JIT_CACHE_STACK_OFFSET));
#endif
    a.test(x86::r10, x86::r10);
    a.jz(return_block);
    a.cmp(x86::byte_ptr(x86::r10, offsetof(CodeCache, no_chain)), asmjit::imm(0));
    a.jne(return_block);

    // Resolve the successor from the code cache without a host call. The
    // checks mirror `code_cache_lookup`: the tag and mapping must match, the
    // block generation must be current, paranoid mode always goes to the
    // resolver, and only a compiled block has a chain entry.
    a.mov(x86::edx, x86::eax);
    a.mov(x86::edx, x86::eax);
    a.shr(x86::edx, 2);
    a.and_(x86::edx, asmjit::imm(BLOCK_CACHE_BLOCKS - 1));
    a.imul(x86::rdx, x86::rdx, asmjit::imm((s32)sizeof(CachedBlock)));
    a.mov(x86::rcx, x86::qword_ptr(x86::r10, offsetof(CodeCache, blocks)));
    a.add(x86::rcx, x86::rdx);
    a.cmp(x86::dword_ptr(x86::rcx, offsetof(CachedBlock, pc)), x86::eax);
    a.jne(slow_chain);
    a.cmp(x86::byte_ptr(x86::r10, offsetof(CodeCache, paranoid)), asmjit::imm(0));
    a.jne(slow_chain);
    a.mov(x86::edx, x86::dword_ptr(x86::rbp, offsetof(Bus, code_generation)));
    a.cmp(x86::dword_ptr(x86::rcx, offsetof(CachedBlock, generation)), x86::edx);
    a.jne(slow_chain);
    a.mov(x86::edx, x86::dword_ptr(x86::rbp, offsetof(Bus, map_generation)));
    a.cmp(x86::dword_ptr(x86::rcx, offsetof(CachedBlock, map_generation)), x86::edx);
    a.jne(slow_chain);
    a.mov(x86::rax, x86::qword_ptr(x86::rcx, offsetof(CachedBlock, jit_chain_entry)));
    a.test(x86::rax, x86::rax);
    a.jz(slow_chain);
    a.jmp(enter_next);

    a.bind(slow_chain);
#if defined(_WIN32)
    a.mov(x86::rcx, x86::rbx);
    a.mov(x86::rdx, x86::rbp);
    a.mov(x86::r8, x86::r10);
#else
    a.mov(x86::rdi, x86::rbx);
    a.mov(x86::rsi, x86::rbp);
    a.mov(x86::rdx, x86::r10);
#endif
    a.mov(x86::rax, asmjit::imm((uint64_t)(uintptr_t)&cpu_jit_chain));
    a.call(x86::rax);
    a.test(x86::rax, x86::rax);
    a.jz(return_block);

    a.bind(enter_next);
    // The successor reuses the root block's saved registers and start-cycle
    // slot; its own return path restores them when the chain ends.
    a.jmp(x86::rax);

    a.bind(return_block);
    a.mov(x86::byte_ptr(x86::rbx, offsetof(Cpu, in_delay_slot)), asmjit::imm(0));
    a.mov(x86::rax, JIT_CYCLES_REG);
    a.mov(x86::qword_ptr(x86::rbx, offsetof(Cpu, cycles_total)), JIT_CYCLES_REG);
    a.sub(x86::rax, x86::qword_ptr(x86::rsp, JIT_START_CYCLES_OFFSET));
    a.add(x86::rsp, JIT_FRAME_SIZE);
#if defined(_WIN32)
    a.pop(x86::rdi);
#endif
    a.pop(x86::r15);
    a.pop(x86::r14);
    a.pop(x86::r13);
    a.pop(x86::r12);
    a.pop(x86::rbp);
    a.pop(x86::rbx);
    a.ret();

    // Out-of-line checked stubs. A fault handler patches the matching slot to
    // jump here; the stub redoes the access and resumes the block.
    for (u32 i = 0; i < emit->count; i++) {
        JitStub& stub = emit->stubs[i];
        a.bind(stub.label);
        stub.stub_offset = (u32)a.offset();
        emit_checked_access(a, stub.op, stub.guest_pc, stub.size_sign, stub.is_store, return_block,
                            stub.stop, stub.continuation);
    }
}

static JitCallsite* find_callsite(JitContext* jit, u8* host_pc, JitSpan** out_span) {
    for (u32 i = 0; i < jit->span_count; i++) {
        JitSpan* span = &jit->spans[i];
        if (host_pc < span->rx || host_pc >= span->rx + span->size) {
            continue;
        }
        for (u32 j = 0; j < span->site_count; j++) {
            JitCallsite* site = &jit->sites[span->site_start + j];
            if (host_pc == span->rx + site->access_offset) {
                *out_span = span;
                return site;
            }
        }
        return nullptr;
    }
    return nullptr;
}

// Turns the callsite's slot into `jmp rel32` to its checked stub. The slot is
// written through the dual-mapped writable alias, so the handler never changes
// page protection. Returns the slot address to resume at.
static u8* patch_callsite(JitContext* jit, JitSpan* span, JitCallsite* site) {
    u8* slot = span->rw + site->slot_offset;
    if (slot == nullptr) {
        return nullptr;
    }
    if (slot[0] == 0xE9) {
        return span->rx + site->slot_offset;
    }
    u8* stub = span->rx + site->stub_offset;
    int32_t rel = (int32_t)(stub - (span->rx + site->slot_offset + 5));
    slot[0] = 0xE9;
    slot[1] = (u8)rel;
    slot[2] = (u8)((u32)rel >> 8);
    slot[3] = (u8)((u32)rel >> 16);
    slot[4] = (u8)((u32)rel >> 24);
    jit->patch_count++;
    return span->rx + site->slot_offset;
}

// Shared by the platform handlers. Returns the slot to resume at, or null when
// the fault is not one of this machine's patched accesses.
static u8* handle_fault(u8* host_pc, u8* fault_addr, bool write) {
    JitFaultState& state = t_fault;
    if (state.jit == nullptr || state.in_handler || state.base == nullptr ||
        state.size <= 0) {
        return nullptr;
    }
    if (fault_addr < state.base || fault_addr >= state.base + state.size) {
        return nullptr;
    }
    JitSpan* span = nullptr;
    JitCallsite* site = find_callsite(state.jit, host_pc, &span);
    if (site == nullptr || (site->is_write != 0) != write) {
        return nullptr;
    }
    state.in_handler = true;
    u8* resume = patch_callsite(state.jit, span, site);
    if (resume != nullptr) {
        slow_pc_mark(state.jit, site->guest_pc);
    }
    state.in_handler = false;
    return resume;
}

#if defined(_WIN32)
static LONG CALLBACK jit_fault_handler(EXCEPTION_POINTERS* info) {
    EXCEPTION_RECORD* record = info ? info->ExceptionRecord : nullptr;
    CONTEXT* context = info ? info->ContextRecord : nullptr;
    if (record == nullptr || context == nullptr ||
        record->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    ULONG_PTR mode = record->ExceptionInformation[0];
    if (mode != 0 && mode != 1) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    u8* address = (u8*)(uintptr_t)record->ExceptionInformation[1];
    u8* pc = (u8*)(uintptr_t)context->Rip;
    u8* resume = handle_fault(pc, address, mode == 1);
    if (resume == nullptr) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    context->Rip = (DWORD64)(uintptr_t)resume;
    return EXCEPTION_CONTINUE_EXECUTION;
}

static bool install_fault_handler() {
    static bool installed = AddVectoredExceptionHandler(1, jit_fault_handler) != nullptr;
    return installed;
}
#elif defined(__linux__)
static struct sigaction g_previous_sigsegv;

static void jit_fault_handler(int sig, siginfo_t* info, void* raw) {
    ucontext_t* context = (ucontext_t*)raw;
    u8* address = info ? (u8*)info->si_addr : nullptr;
    u8* pc = (u8*)(uintptr_t)context->uc_mcontext.gregs[REG_RIP];
    bool write = (context->uc_mcontext.gregs[REG_ERR] & 0x2) != 0;
    u8* resume = handle_fault(pc, address, write);
    if (resume != nullptr) {
        context->uc_mcontext.gregs[REG_RIP] = (greg_t)(uintptr_t)resume;
        return;
    }
    if ((g_previous_sigsegv.sa_flags & SA_SIGINFO) != 0 &&
        g_previous_sigsegv.sa_sigaction != nullptr) {
        g_previous_sigsegv.sa_sigaction(sig, info, raw);
        return;
    }
    if (g_previous_sigsegv.sa_handler != SIG_DFL && g_previous_sigsegv.sa_handler != SIG_IGN) {
        g_previous_sigsegv.sa_handler(sig);
        return;
    }
    signal(SIGSEGV, SIG_DFL);
    raise(SIGSEGV);
}

static bool install_fault_handler() {
    static bool installed = [] {
        struct sigaction action = {};
        action.sa_sigaction = jit_fault_handler;
        action.sa_flags = SA_SIGINFO;
        sigemptyset(&action.sa_mask);
        return sigaction(SIGSEGV, &action, &g_previous_sigsegv) == 0;
    }();
    return installed;
}
#else
static bool install_fault_handler() { return false; }
#endif

static void jit_bind(void* ctx, Bus* bus) {
    DCHECK(ctx);
    DCHECK(bus);
    t_fault.jit = (JitContext*)ctx;
    t_fault.base = bus->fastmem_base;
    t_fault.size = (bus->window && bus->fastmem_base) ? bus->window->size : 0;
    t_fault.in_handler = false;
}

static void jit_unbind(void* ctx) {
    if (t_fault.jit == ctx) {
        t_fault.jit = nullptr;
        t_fault.base = nullptr;
        t_fault.size = 0;
        t_fault.in_handler = false;
    }
}

static void jit_clear_slow(void* ctx) {
    if (ctx != nullptr) {
        ((JitContext*)ctx)->slow_pc_count = 0;
    }
}

} // namespace

static void* jit_compile(void* ctx, Bus* bus, CachedBlock* block) {
    DCHECK(bus);
    JitContext* jit = (JitContext*)ctx;
    DCHECK(jit);
    DCHECK(block);
    block->jit_chain_entry = nullptr;
    asmjit::JitRuntime& runtime = jit_runtime();

    asmjit::CodeHolder code;
    asmjit::Error err = code.init(runtime.environment(), runtime.cpu_features());
    if (err != asmjit::Error::kOk) {
        std::println(stderr, "jit: code.init failed: {}", (u32)err);
        return nullptr;
    }

    x86::Assembler a(&code);
    JitEmitState emit{};
    emit_block(a, bus, block, &emit, jit->fault_handler, jit);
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

    if (jit->span_count >= JIT_MAX_SPANS ||
        jit->site_count + emit.count > JIT_MAX_SITES) {
        runtime.allocator().release(span.rx());
        return nullptr;
    }

    // Publish the chain entry only after every allocation and capacity check
    // succeeds. A rejected block keeps a null chain entry so the generated
    // code cannot jump into a released span.
    block->jit_chain_entry = (u8*)span.rx() + emit.chain_offset;

    u32 const site_start = jit->site_count;
    for (u32 i = 0; i < emit.count; i++) {
        JitStub const& stub = emit.stubs[i];
        JitCallsite& site = jit->sites[jit->site_count++];
        site = {};
        site.access_offset = stub.access_offset;
        site.slot_offset = stub.slot_offset;
        site.stub_offset = stub.stub_offset;
        site.guest_pc = stub.guest_pc;
        site.width = (u16)(stub.size_sign & 7u);
        site.sign = (stub.size_sign & 8u) != 0;
        site.is_write = stub.is_store;
        site.dst = stub.op->rt;
        site.load_mode = stub.op->load_mode;
    }

    JitSpan& info = jit->spans[jit->span_count++];
    info.rx = (u8*)span.rx();
    info.rw = (u8*)span.rw();
    info.size = (iz)code.code_size();
    info.site_start = site_start;
    info.site_count = emit.count;
    jit->compile_count++;
    return span.rx();
}

static void jit_flush(void* ctx) {
    JitContext* jit = (JitContext*)ctx;
    if (jit == nullptr) {
        return;
    }
    for (u32 i = 0; i < jit->span_count; i++) {
        jit_runtime().allocator().release(jit->spans[i].rx);
    }
    jit->span_count = 0;
    jit->site_count = 0;
}

bool jit_host_supported() { return asmjit::Environment::host().is_arch_x64(); }

u64 jit_compile_count(JitBackend* jit) {
    if (jit == nullptr || jit->ctx == nullptr) {
        return 0;
    }
    return ((JitContext*)jit->ctx)->compile_count;
}

u64 jit_patch_count(JitBackend* jit) {
    if (jit == nullptr || jit->ctx == nullptr) {
        return 0;
    }
    return ((JitContext*)jit->ctx)->patch_count;
}

JitBackend* jit_create(Arena* arena) {
    CHECK(arena);
    JitContext* ctx = push_struct(arena, JitContext);
    ctx->span_count = 0;
    ctx->compile_count = 0;
    ctx->patch_count = 0;
    ctx->site_count = 0;
    ctx->slow_pc_count = 0;
    ctx->fault_handler = install_fault_handler();

    JitBackend* jit = push_struct(arena, JitBackend);
    jit->ctx = ctx;
    jit->compile = jit_compile;
    jit->flush = jit_flush;
    jit->bind = jit_bind;
    jit->unbind = jit_unbind;
    jit->clear_slow = jit_clear_slow;
    return jit;
}
