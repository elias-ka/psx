// POSIX implementation of the psx v2 OS layer.
#include "base.h"

#include <sys/mman.h>
#include <unistd.h>

#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS MAP_ANON
#endif

iz os_page_size() {
    static iz page = (iz)sysconf(_SC_PAGESIZE);
    return page;
}

void *os_reserve(iz cap) {
    if (cap <= 0) {
        return nullptr;
    }
    void *p = mmap(nullptr, (uz)cap, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? nullptr : p;
}

bool os_commit_range(void *start, iz len) {
    if (len <= 0) {
        return true;
    }
    return mprotect(start, (uz)len, PROT_READ | PROT_WRITE) == 0;
}

void os_release(void *map, uz cap) {
    munmap(map, cap);
}
