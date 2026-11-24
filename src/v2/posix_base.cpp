// POSIX implementation of the psx v2 OS layer.
#include "base.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS MAP_ANON
#endif

iz os_page_size() {
    static iz page = (iz)sysconf(_SC_PAGESIZE);
    return page;
}

u64 os_time_ns() {
    timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (u64)now.tv_sec * 1'000'000'000ull + (u64)now.tv_nsec;
}

void* os_reserve(iz cap) {
    if (cap <= 0) {
        return nullptr;
    }
    void* p = mmap(nullptr, (uz)cap, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    return p == MAP_FAILED ? nullptr : p;
}

bool os_commit_range(void* start, iz len) {
    if (len <= 0) {
        return true;
    }
    return mprotect(start, (uz)len, PROT_READ | PROT_WRITE) == 0;
}

void os_release(void* map, uz cap) { munmap(map, cap); }

bool file_map(Str path, FileMap* out) {
    CHECK(out);
    *out = {};
    if (path.len <= 0 || path.len >= 4096) {
        return false;
    }

    char buffer[4096];
    mem_copy(buffer, path.data, path.len);
    buffer[path.len] = 0;

    int fd = open(buffer, O_RDONLY);
    if (fd < 0) {
        return false;
    }
    bool keep = false;
    DEFER(if (!keep) close(fd));

    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size <= 0) {
        return false;
    }

    void* data = mmap(nullptr, (uz)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (data == MAP_FAILED) {
        return false;
    }
    DEFER(if (!keep) munmap(data, (uz)st.st_size));

    out->mapping = (void*)(iz)fd;
    out->data = (u8 const*)data;
    out->size = (uz)st.st_size;
    keep = true;
    return true;
}

void file_unmap(FileMap* map) {
    if (!map) {
        return;
    }
    if (map->data) {
        munmap((void*)map->data, map->size);
    }
    if (map->mapping) {
        close((int)(iz)map->mapping);
    }
    *map = {};
}
