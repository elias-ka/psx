// Foundation for psx v2: types, memory arenas, and strings.
//
// Arena design is derived from skeeto/prospero (UNLICENSE) and
// EpicGames/raddebugger (MIT); see THIRD_PARTY_NOTICES.md. This file is
// intentionally free of templates (except the string-literal constructor) and
// does not pull in any platform headers; the OS layer lives in
// win32_base.cpp / posix_base.cpp.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

// NOLINTBEGIN(readability-identifier-naming)
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

using s8 = std::int8_t;
using s16 = std::int16_t;
using s32 = std::int32_t;
using s64 = std::int64_t;

using b32 = std::int32_t;
using f32 = float;
using f64 = double;

using iz = std::ptrdiff_t; // signed index, pointer difference
using uz = std::size_t;    // unsigned size
// NOLINTEND(readability-identifier-naming)

// Diagnostics
//
// CHECK    always enabled.
// DCHECK   debug-only (compiled out under NDEBUG).
// NOTREACHED marks a path that must never execute.
//
// These are intentionally simpler than Google's: no streaming and no
// message expressions. Failure prints file, line, and condition, then aborts.

[[noreturn]] void check_fail(char const* file, int line, char const* expression);

#define CHECK(condition) ((condition) ? (void)0 : check_fail(__FILE__, __LINE__, #condition))

#if defined(NDEBUG)
#define DCHECK(condition) ((void)0)
#else
#define DCHECK(condition) CHECK(condition)
#endif

#define NOTREACHED() check_fail(__FILE__, __LINE__, "NOTREACHED")

// Memory helpers

inline void mem_copy(void* dst, void const* src, iz len) {
    DCHECK(len >= 0);
    if (len) {
        std::memcpy(dst, src, (uz)len);
    }
}

inline void mem_move(void* dst, void const* src, iz len) {
    DCHECK(len >= 0);
    if (len) {
        std::memmove(dst, src, (uz)len);
    }
}

inline void mem_set(void* dst, u8 value, iz len) {
    DCHECK(len >= 0);
    if (len) {
        std::memset(dst, value, (uz)len);
    }
}

inline void mem_zero(void* dst, iz len) { mem_set(dst, 0, len); }

inline bool is_pow2(uz x) { return x != 0 && (x & (x - 1)) == 0; }

inline iz align_up(iz value, iz align) {
    DCHECK(value >= 0);
    DCHECK(align > 0 && is_pow2((uz)align));
    return (iz)(((uz)value + (uz)align - 1) & ~((uz)align - 1));
}

inline iz align_down(iz value, iz align) {
    DCHECK(value >= 0);
    DCHECK(align > 0 && is_pow2((uz)align));
    return (iz)((uz)value & ~((uz)align - 1));
}

// Round up to any positive alignment, not just powers of two.
inline iz align_up_to(iz value, iz align) {
    DCHECK(value >= 0);
    DCHECK(align > 0);
    iz remainder = value % align;
    return remainder ? value + (align - remainder) : value;
}

// Byte-lane mask for a little-endian register access of `width` bytes.
inline u32 width_mask(u32 width) {
    switch (width) {
    case 1:
        return 0xFFu;
    case 2:
        return 0xFFFFu;
    default:
        return 0xFFFFFFFFu;
    }
}

// OS layer. Implemented once per platform in win32_base.cpp or
// posix_base.cpp (CMake selects exactly one).

iz os_page_size();
void* os_reserve(iz cap);
bool os_commit_range(void* start, iz len);
void os_release(void* map, uz cap);
[[noreturn]] void os_oom();

// Monotonic host time in nanoseconds. Used by diagnostics and benchmarks;
// never on a hot path.
u64 os_time_ns();

// Arenas
//
// An Arena owns one reserved address range. The Arena header lives at the
// start of that reservation, so creating one performs no heap allocation.
// Pages are committed on demand in grains (64 KiB by default).
//
// Lifetime:
//   Arena *a = arena_create(64 << 20);
//   ...
//   arena_destroy(a);
//
// Arenas are not thread-safe. Use one arena per thread, or external
// synchronization.

inline constexpr iz ARENA_HEADER_OFFSET = 128;
inline constexpr iz ARENA_DEFAULT_COMMIT = 64 << 10;

struct Arena {
    void* map;    // reservation base, for release
    uz map_cap;   // full reservation size
    u8* base;     // first allocatable byte (map + ARENA_HEADER_OFFSET)
    u8* beg;      // next allocation
    u8* end;      // end of committed space
    iz cap;       // reserved payload bytes
    iz committed; // committed payload bytes
    iz grain;     // commit granularity
};

static_assert(sizeof(Arena) <= (uz)ARENA_HEADER_OFFSET,
              "Arena header must fit in the reservation header area");

Arena* arena_create(iz reserve, iz commit = ARENA_DEFAULT_COMMIT);
void arena_destroy(Arena* a);

void* arena_push(Arena* a, iz size, iz align = 8);
void* arena_push_zero(Arena* a, iz size, iz align = 8);

iz arena_pos(Arena* a);
void arena_pop_to(Arena* a, iz pos);
void arena_clear(Arena* a);

// Convenience macros. These only use sizeof/alignof at the call site, so
// they instantiate nothing.
#define push_array(a, T, n) ((T*)arena_push_zero((a), (iz)sizeof(T) * (iz)(n), (iz)alignof(T)))
#define push_array_no_zero(a, T, n) ((T*)arena_push((a), (iz)sizeof(T) * (iz)(n), (iz)alignof(T)))
#define push_struct(a, T) ((T*)arena_push_zero((a), (iz)sizeof(T), (iz)alignof(T)))
#define push_bytes(a, n) ((u8*)arena_push((a), (iz)(n), 1))

#define countof(a) (iz)(sizeof(a) / sizeof(*(a)))

// Scratch scopes

struct Scratch {
    Arena* arena;
    iz pos;
};

static inline Scratch scratch_begin(Arena* a) { return {a, arena_pos(a)}; }

static inline void scratch_end(Scratch scratch) { arena_pop_to(scratch.arena, scratch.pos); }

// RAII wrapper for temporary allocations. Non-copyable and non-movable so
// it cannot escape the scope it was created in. Guards must unwind LIFO and
// must not outlive their arena.
struct ScratchGuard {
    Scratch scratch;

    explicit ScratchGuard(Arena* a) : scratch{scratch_begin(a)} {}
    ~ScratchGuard() { scratch_end(scratch); }

    ScratchGuard(ScratchGuard const&) = delete;
    ScratchGuard& operator=(ScratchGuard const&) = delete;
    ScratchGuard(ScratchGuard&&) = delete;
    ScratchGuard& operator=(ScratchGuard&&) = delete;
};

// Strings
//
// Str is a non-owning view. It does not allocate and does not null-terminate.
// Use str_clone/str_concat when the bytes need to live in an arena.

struct Str {
    union {
        u8* data = 0;
        char const* cdata;
    };
    iz len = 0;

    Str() = default;

    constexpr Str(u8* data, iz len) : data{data}, len{len} {}

    template <iz N>
    constexpr Str(char const (&s)[N]) : cdata{s}, len{N - 1} {}

    u8& operator[](iz i) {
        DCHECK(i >= 0 && i < len);
        return data[i];
    }

    u8 operator[](iz i) const {
        DCHECK(i >= 0 && i < len);
        return data[i];
    }

    bool operator==(Str s) const {
        return len == s.len && (!len || !std::memcmp(data, s.data, (uz)len));
    }

    bool operator!=(Str s) const { return !(*this == s); }

    operator std::string_view() const {
        return len ? std::string_view((char const*)data, (uz)len) : std::string_view();
    }
};

struct Cut {
    Str head;
    Str tail;
    bool ok;
};

inline Str str_from_cstr(char const* s) {
    if (!s) {
        return {};
    }
    return {(u8*)s, (iz)std::strlen(s)};
}

inline Str str_span(u8* beg, u8* end) {
    DCHECK(end >= beg);
    return {beg, (iz)(end - beg)};
}

inline Str str_take_head(Str s, iz n) {
    DCHECK(n >= 0 && n <= s.len);
    s.len = n;
    return s;
}

inline Str str_cut_head(Str s, iz n) {
    DCHECK(n >= 0 && n <= s.len);
    s.data += n;
    s.len -= n;
    return s;
}

inline Str str_take_tail(Str s, iz n) { return str_cut_head(s, s.len - n); }

inline Str str_cut_tail(Str s, iz n) { return str_take_head(s, s.len - n); }

inline bool str_is_empty(Str s) { return s.len == 0; }

inline s32 str_compare(Str a, Str b) {
    iz len = a.len < b.len ? a.len : b.len;
    for (iz i = 0; i < len; i++) {
        s32 d = (s32)a[i] - (s32)b[i];
        if (d) {
            return d;
        }
    }
    return a.len < b.len ? -1 : a.len > b.len;
}

inline bool str_equal_fold(Str a, Str b) {
    if (a.len != b.len) {
        return false;
    }
    for (iz i = 0; i < a.len; i++) {
        u8 ca = a[i];
        u8 cb = b[i];
        if (ca >= 'A' && ca <= 'Z') {
            ca = (u8)(ca + 32);
        }
        if (cb >= 'A' && cb <= 'Z') {
            cb = (u8)(cb + 32);
        }
        if (ca != cb) {
            return false;
        }
    }
    return true;
}

inline bool str_starts_with(Str s, Str prefix) {
    return s.len >= prefix.len && str_take_head(s, prefix.len) == prefix;
}

inline bool str_ends_with(Str s, Str suffix) {
    return s.len >= suffix.len && str_take_tail(s, suffix.len) == suffix;
}

inline iz str_find(Str s, Str needle) {
    if (!needle.len) {
        return 0;
    }
    if (needle.len > s.len) {
        return -1;
    }
    iz last = s.len - needle.len;
    for (iz i = 0; i <= last; i++) {
        if (s.data[i] == needle.data[0] && !std::memcmp(s.data + i, needle.data, (uz)needle.len)) {
            return i;
        }
    }
    return -1;
}

inline bool str_contains(Str s, Str needle) { return str_find(s, needle) >= 0; }

inline Cut str_cut(Str s, u8 c) {
    iz i = 0;
    for (; i < s.len && s[i] != c; i++) {
    }
    Cut r = {};
    r.ok = i < s.len;
    r.head = str_take_head(s, i);
    r.tail = str_cut_head(s, i + (r.ok ? 1 : 0));
    return r;
}

inline bool str_is_space(u8 c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v';
}

inline Str str_trim_left(Str s) {
    for (; s.len && str_is_space(s.data[0]); s.data++, s.len--) {
    }
    return s;
}

inline Str str_trim_right(Str s) {
    for (; s.len && str_is_space(s.data[s.len - 1]); s.len--) {
    }
    return s;
}

inline Str str_trim(Str s) { return str_trim_left(str_trim_right(s)); }

inline Str str_clone(Arena* a, Str s) {
    if (!s.len) {
        return {};
    }
    u8* data = push_bytes(a, s.len);
    mem_copy(data, s.data, s.len);
    return {data, s.len};
}

inline Str str_concat(Arena* a, Str head, Str tail) {
    iz len = head.len + tail.len;
    if (!len) {
        return {};
    }
    u8* data = push_bytes(a, len);
    mem_copy(data, head.data, head.len);
    mem_copy(data + head.len, tail.data, tail.len);
    return {data, len};
}

inline Str str_join(Arena* a, Str dir, Str name) {
    if (!name.len) {
        return dir;
    }
    if (!dir.len || dir == ".") {
        return name;
    }
    Str with_slash = str_concat(a, dir, "/");
    return str_concat(a, with_slash, name);
}

inline char* str_to_cstr(Arena* a, Str s) {
    char* cstr = (char*)arena_push(a, s.len + 1, 1);
    mem_copy(cstr, s.data, s.len);
    cstr[s.len] = 0;
    return cstr;
}

inline u64 str_hash(Str s) {
    u64 h = 0x100;
    for (iz i = 0; i < s.len; i++) {
        h ^= s[i];
        h *= 1111111111111111111ull;
    }
    return h;
}

// File helpers. Cold paths: they allocate from the provided arena and use
// stdio, so keep them out of hot emulator code.

bool file_read(Arena* arena, Str path, Str* out);
bool file_exists(Str path);

// Read-only file mapping for large media such as disc images. The mapping is
// not arena memory and must be released with file_unmap.
struct FileMap {
    void* mapping = nullptr;
    void* file = nullptr;
    u8 const* data = nullptr;
    uz size = 0;
};

bool file_map(Str path, FileMap* out);
void file_unmap(FileMap* map);
