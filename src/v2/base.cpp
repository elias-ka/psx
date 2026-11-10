// Platform-neutral Arena implementation for psx v2.
//
// The OS layer (reserve/commit/release) is implemented by win32_base.cpp or
// posix_base.cpp; CMake selects exactly one of them.
//
// Derived from skeeto/prospero (UNLICENSE) and EpicGames/raddebugger (MIT);
// see THIRD_PARTY_NOTICES.md.
#include "base.h"

#include <cstdio>
#include <cstdlib>

[[noreturn]] void check_fail(char const *file, int line, char const *expression) {
    std::fprintf(stderr, "%s:%d: check failed: %s\n", file, line, expression);
    std::abort();
}

[[noreturn]] void os_oom() {
    std::fputs("psx2: out of memory\n", stderr);
    std::abort();
}

// Commit the part of the payload ending at `upto`. The caller guarantees
// that base + committed is page-aligned.
static bool os_commit(Arena *a, iz upto) {
    if (upto <= a->committed) {
        return true;
    }
    u8 *start = a->base + a->committed;
    DCHECK(((uz)start & ((uz)os_page_size() - 1)) == 0);
    return os_commit_range(start, upto - a->committed);
}

static void arena_grow(Arena *a, iz need) {
    DCHECK(a);
    DCHECK(need >= 0);

    iz used = (iz)(a->beg - a->base);
    if (need > a->cap - used) {
        os_oom();
    }

    iz required = used + need;
    iz offset = ARENA_HEADER_OFFSET + required;
    iz target = align_up_to(offset, a->grain) - ARENA_HEADER_OFFSET;
    if (target < a->committed) {
        target = a->committed;
    }
    if (target > a->cap) {
        target = a->cap;
    }
    if (target < required || target == a->committed) {
        os_oom();
    }

    if (!os_commit(a, target)) {
        os_oom();
    }
    a->committed = target;
    a->end = a->base + target;
}

Arena *arena_create(iz reserve, iz commit) {
    iz page = os_page_size();
    CHECK(page > 0 && is_pow2((uz)page));
    CHECK(page >= ARENA_HEADER_OFFSET);

    if (reserve < page * 2) {
        reserve = page * 2;
    }
    reserve = align_up(reserve, page);

    if (commit < page) {
        commit = page;
    }
    commit = align_up(commit, page);

    void *map = os_reserve(reserve);
    if (!map || !os_commit_range(map, page)) {
        if (map) {
            os_release(map, (uz)reserve);
        }
        os_oom();
    }

    Arena *a = (Arena *)map;
    a->map = map;
    a->map_cap = (uz)reserve;
    a->base = (u8 *)map + ARENA_HEADER_OFFSET;
    a->beg = a->base;
    a->committed = page - ARENA_HEADER_OFFSET;
    a->end = a->base + a->committed;
    a->cap = reserve - ARENA_HEADER_OFFSET;
    a->grain = commit <= a->cap ? commit : page;
    return a;
}

void arena_destroy(Arena *a) {
    if (!a) {
        return;
    }
    os_release(a->map, a->map_cap);
}

void *arena_push(Arena *a, iz size, iz align) {
    DCHECK(a);
    DCHECK(size >= 0);
    DCHECK(size <= a->cap);
    DCHECK(align > 0 && is_pow2((uz)align));

    uz addr = (uz)a->beg;
    uz aligned = (addr + (uz)align - 1) & ~((uz)align - 1);
    iz pad = (iz)(aligned - addr);
    iz need = pad + size;

    if (need > (iz)(a->end - a->beg)) {
        arena_grow(a, need);
    }

    u8 *p = a->beg + pad;
    a->beg = p + size;
    return p;
}

void *arena_push_zero(Arena *a, iz size, iz align) {
    void *p = arena_push(a, size, align);
    mem_zero(p, size);
    return p;
}

iz arena_pos(Arena *a) {
    DCHECK(a);
    return (iz)(a->beg - a->base);
}

void arena_pop_to(Arena *a, iz pos) {
    DCHECK(a);
    DCHECK(pos >= 0 && pos <= arena_pos(a));
    a->beg = a->base + pos;
}

void arena_clear(Arena *a) {
    arena_pop_to(a, 0);
}
