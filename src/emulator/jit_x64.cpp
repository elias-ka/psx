#include "jit.h"

#include <asmjit/x86.h>

// Phase 1 scaffold: the backend is intentionally a no-op until the block
// translator lands. Returning null keeps every block on cpu_run_block.
static void* jit_compile(void*, Bus*, CachedBlock*) { return nullptr; }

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
