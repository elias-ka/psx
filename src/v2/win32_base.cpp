// Win32 implementation of the psx v2 OS layer.
#include "base.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

iz os_page_size() {
    static iz page = []() -> iz {
        SYSTEM_INFO info;
        GetSystemInfo(&info);
        return (iz)info.dwPageSize;
    }();
    return page;
}

u64 os_time_ns() {
    static u64 frequency = []() -> u64 {
        LARGE_INTEGER value;
        QueryPerformanceFrequency(&value);
        return (u64)value.QuadPart;
    }();
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);
    u64 ticks = (u64)counter.QuadPart;
    return ticks / frequency * 1'000'000'000ull + ticks % frequency * 1'000'000'000ull / frequency;
}

void* os_reserve(iz cap) {
    if (cap <= 0) {
        return nullptr;
    }
    return VirtualAlloc(nullptr, (SIZE_T)cap, MEM_RESERVE, PAGE_NOACCESS);
}

bool os_commit_range(void* start, iz len) {
    if (len <= 0) {
        return true;
    }
    return VirtualAlloc(start, (SIZE_T)len, MEM_COMMIT, PAGE_READWRITE) != nullptr;
}

void os_release(void* map, uz) { VirtualFree(map, 0, MEM_RELEASE); }

bool file_map(Str path, FileMap* out) {
    CHECK(out);
    *out = {};
    if (path.len <= 0 || path.len >= 4096) {
        return false;
    }

    char buffer[4096];
    mem_copy(buffer, path.data, path.len);
    buffer[path.len] = 0;

    HANDLE file = CreateFileA(buffer, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    bool keep = false;
    DEFER(if (!keep) CloseHandle(file));

    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0) {
        return false;
    }

    HANDLE mapping = CreateFileMappingA(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!mapping) {
        return false;
    }
    DEFER(if (!keep) CloseHandle(mapping));

    void* data = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    if (!data) {
        return false;
    }
    DEFER(if (!keep) UnmapViewOfFile(data));

    out->mapping = mapping;
    out->file = file;
    out->data = (u8 const*)data;
    out->size = (uz)size.QuadPart;
    keep = true;
    return true;
}

void file_unmap(FileMap* map) {
    if (!map) {
        return;
    }
    if (map->data) {
        UnmapViewOfFile((void const*)map->data);
    }
    if (map->mapping) {
        CloseHandle((HANDLE)map->mapping);
    }
    if (map->file) {
        CloseHandle((HANDLE)map->file);
    }
    *map = {};
}
