// Win32 implementation of the psx v2 OS layer.
#include "base.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>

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
    DEFER({
        if (!keep)
            CloseHandle(file);
    });

    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0) {
        return false;
    }

    HANDLE mapping = CreateFileMappingA(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!mapping) {
        return false;
    }
    DEFER({
        if (!keep)
            CloseHandle(mapping);
    });

    void* data = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    if (!data) {
        return false;
    }
    DEFER({
        if (!keep)
            UnmapViewOfFile(data);
    });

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

static sockaddr_in socket_address(char const* host, u16 port) {
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    char const* text = host && host[0] ? host : "127.0.0.1";
    if (InetPtonA(AF_INET, text, &address.sin_addr) != 1) {
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    }
    return address;
}

bool os_socket_init() {
    static bool initialized = []() -> bool {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    return initialized;
}

OsSocket os_socket_listen(char const* host, u16 port, u16* bound_port) {
    if (!os_socket_init()) {
        return OS_SOCKET_INVALID;
    }
    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET) {
        return OS_SOCKET_INVALID;
    }
    BOOL reuse = TRUE;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, (char const*)&reuse, sizeof(reuse));

    sockaddr_in address = socket_address(host, port);
    if (bind(listener, (sockaddr const*)&address, sizeof(address)) != 0 ||
        listen(listener, 4) != 0) {
        closesocket(listener);
        return OS_SOCKET_INVALID;
    }

    sockaddr_in actual = {};
    int actual_len = (int)sizeof(actual);
    if (getsockname(listener, (sockaddr*)&actual, &actual_len) == 0 && bound_port) {
        *bound_port = ntohs(actual.sin_port);
    }
    return (OsSocket)(uintptr_t)listener;
}

OsSocket os_socket_connect(char const* host, u16 port) {
    if (!os_socket_init()) {
        return OS_SOCKET_INVALID;
    }
    SOCKET socket_handle = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (socket_handle == INVALID_SOCKET) {
        return OS_SOCKET_INVALID;
    }
    sockaddr_in address = socket_address(host, port);
    if (connect(socket_handle, (sockaddr const*)&address, sizeof(address)) != 0) {
        closesocket(socket_handle);
        return OS_SOCKET_INVALID;
    }
    return (OsSocket)(uintptr_t)socket_handle;
}

OsSocket os_socket_accept(OsSocket listener, u32 timeout_ms) {
    if (listener == OS_SOCKET_INVALID) {
        return OS_SOCKET_INVALID;
    }
    fd_set set;
    FD_ZERO(&set);
    FD_SET((SOCKET)listener, &set);
    timeval timeout = {};
    timeout.tv_sec = (long)(timeout_ms / 1000);
    timeout.tv_usec = (long)((timeout_ms % 1000) * 1000);
    int ready = select(0, &set, nullptr, nullptr, &timeout);
    if (ready <= 0) {
        return OS_SOCKET_INVALID;
    }
    SOCKET client = accept((SOCKET)listener, nullptr, nullptr);
    return client == INVALID_SOCKET ? OS_SOCKET_INVALID : (OsSocket)(uintptr_t)client;
}

bool os_socket_wait_readable(OsSocket socket_handle, u32 timeout_ms) {
    if (socket_handle == OS_SOCKET_INVALID) {
        return false;
    }
    fd_set set;
    FD_ZERO(&set);
    FD_SET((SOCKET)socket_handle, &set);
    timeval timeout = {};
    timeout.tv_sec = (long)(timeout_ms / 1000);
    timeout.tv_usec = (long)((timeout_ms % 1000) * 1000);
    return select(0, &set, nullptr, nullptr, &timeout) > 0;
}

iz os_socket_recv(OsSocket socket_handle, void* data, iz cap) {
    if (socket_handle == OS_SOCKET_INVALID || cap <= 0) {
        return -1;
    }
    int received = recv((SOCKET)socket_handle, (char*)data, (int)cap, 0);
    return (iz)received;
}

iz os_socket_send(OsSocket socket_handle, void const* data, iz len) {
    if (socket_handle == OS_SOCKET_INVALID || len <= 0) {
        return 0;
    }
    int sent = send((SOCKET)socket_handle, (char const*)data, (int)len, 0);
    return (iz)sent;
}

void os_socket_close(OsSocket socket_handle) {
    if (socket_handle != OS_SOCKET_INVALID) {
        closesocket((SOCKET)socket_handle);
    }
}
