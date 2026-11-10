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

void *os_reserve(iz cap) {
    if (cap <= 0) {
        return nullptr;
    }
    return VirtualAlloc(nullptr, (SIZE_T)cap, MEM_RESERVE, PAGE_NOACCESS);
}

bool os_commit_range(void *start, iz len) {
    if (len <= 0) {
        return true;
    }
    return VirtualAlloc(start, (SIZE_T)len, MEM_COMMIT, PAGE_READWRITE) != nullptr;
}

void os_release(void *map, uz) {
    VirtualFree(map, 0, MEM_RELEASE);
}
