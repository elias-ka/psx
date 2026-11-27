#include "jit.h"

#include "cpu.h"

#include <asmjit/x86.h>

#include <cstddef>
#include <cstdint>
#include <print>

// Phase-1 backend: compile a CachedBlock into a sequence of calls to the
// interpreter's per-op helper. This proves the block ABI, stack alignment, and
// state commit before phases 2 and 3 inline the hot operations.
namespace {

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

void emit_block(asmjit::x86::Assembler& a, CachedBlock const* block) {
    asmjit::Label epilogue = a.new_label();

    a.push(asmjit::x86::rbx);
    a.push(asmjit::x86::rbp);
    a.push(asmjit::x86::r12);
    a.push(asmjit::x86::r13);
    a.push(asmjit::x86::r14);
    a.push(asmjit::x86::r15);

#if defined(_WIN32)
    a.mov(asmjit::x86::rbx, asmjit::x86::rcx);
    a.mov(asmjit::x86::rbp, asmjit::x86::rdx);
    a.sub(asmjit::x86::rsp, 40); // 32-byte shadow space plus alignment
#else
    a.mov(asmjit::x86::rbx, asmjit::x86::rdi);
    a.mov(asmjit::x86::rbp, asmjit::x86::rsi);
    a.sub(asmjit::x86::rsp, 8);
#endif

    a.mov(asmjit::x86::r13,
          asmjit::x86::qword_ptr(asmjit::x86::rbx, offsetof(Cpu, cycles_total)));
    a.mov(asmjit::x86::r14,
          asmjit::imm((uint64_t)(uintptr_t)block));

    for (u32 i = 0; i < block->count; i++) {
#if defined(_WIN32)
        a.mov(asmjit::x86::rcx, asmjit::x86::rbx);
        a.mov(asmjit::x86::rdx, asmjit::x86::rbp);
        a.mov(asmjit::x86::r8, asmjit::x86::r14);
        a.mov(asmjit::x86::r9d, asmjit::imm(i));
#else
        a.mov(asmjit::x86::rdi, asmjit::x86::rbx);
        a.mov(asmjit::x86::rsi, asmjit::x86::rbp);
        a.mov(asmjit::x86::rdx, asmjit::x86::r14);
        a.mov(asmjit::x86::ecx, asmjit::imm(i));
#endif
        a.mov(asmjit::x86::rax,
              asmjit::imm((uint64_t)(uintptr_t)&cpu_jit_step_op));
        a.call(asmjit::x86::rax);
        a.test(asmjit::x86::al, asmjit::x86::al);
        a.jnz(epilogue);
    }

    a.bind(epilogue);
    a.mov(asmjit::x86::byte_ptr(asmjit::x86::rbx, offsetof(Cpu, in_delay_slot)),
          asmjit::imm(0));
    a.mov(asmjit::x86::rax,
          asmjit::x86::qword_ptr(asmjit::x86::rbx, offsetof(Cpu, cycles_total)));
    a.sub(asmjit::x86::rax, asmjit::x86::r13);

#if defined(_WIN32)
    a.add(asmjit::x86::rsp, 40);
#else
    a.add(asmjit::x86::rsp, 8);
#endif
    a.pop(asmjit::x86::r15);
    a.pop(asmjit::x86::r14);
    a.pop(asmjit::x86::r13);
    a.pop(asmjit::x86::r12);
    a.pop(asmjit::x86::rbp);
    a.pop(asmjit::x86::rbx);
    a.ret();
}

} // namespace

static void* jit_compile(void*, Bus*, CachedBlock* block) {
    asmjit::JitRuntime& runtime = jit_runtime();
    asmjit::CodeHolder code;
    asmjit::Error err = code.init(runtime.environment(), runtime.cpu_features());
    if (err != asmjit::Error::kOk) {
        std::println(stderr, "jit: code.init failed: {}", (u32)err);
        return nullptr;
    }

    asmjit::x86::Assembler a(&code);
    emit_block(a, block);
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
