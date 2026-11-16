#include "base.h"

#include <cstdlib>
#include <print>

static void check(bool condition, char const* message) {
    if (!condition) {
        std::println(stderr, "FAIL: {}", message);
        std::abort();
    }
}

static void test_str() {
    Str s = "hello world";
    check(s.len == 11, "literal length");
    check(s == "hello world", "equality");
    check(s != "hello", "inequality");
    check(str_starts_with(s, "hello"), "starts_with");
    check(str_ends_with(s, "world"), "ends_with");
    check(str_find(s, "lo wo") == 3, "find");
    check(str_find(s, "nope") == -1, "find missing");
    check(str_find("", "") == 0, "find empty");
    check(str_contains(s, "world"), "contains");

    Str trimmed = str_trim("  \t hi \r\n");
    check(trimmed == "hi", "trim");

    Cut c = str_cut("a=b", '=');
    check(c.ok && c.head == "a" && c.tail == "b", "cut");
    Cut no_cut = str_cut("abc", '=');
    check(!no_cut.ok && no_cut.head == "abc" && no_cut.tail == "", "cut missing");

    check(str_equal_fold("HeLLo", "hello"), "case-folded equality");
    check(!str_equal_fold("hello", "hell"), "case-folded length");
    check(str_compare("a", "b") < 0, "compare less");
    check(str_compare("abc", "abc") == 0, "compare equal");
    check(str_compare("abcd", "abc") > 0, "compare greater");

    check(str_from_cstr(nullptr).len == 0, "null cstr");
    check(str_from_cstr("abc") == "abc", "cstr length");
}

static void test_arena() {
    Arena* a = arena_create(8 << 20, 64 << 10);
    check(a != nullptr, "arena create");
    check(a->cap >= (8 << 20) - ARENA_HEADER_OFFSET, "arena capacity");
    check(arena_pos(a) == 0, "initial position");

    u8* aligned = (u8*)arena_push(a, 1, 64);
    check(((uz)aligned & 63) == 0, "pointer alignment");
    check(arena_pos(a) >= 1, "position after push");

    u32* values = push_array(a, u32, 1024);
    for (iz i = 0; i < 1024; i++) {
        check(values[i] == 0, "zeroed array");
    }
    for (iz i = 0; i < 1024; i++) {
        values[i] = (u32)i;
    }
    for (iz i = 0; i < 1024; i++) {
        check(values[i] == (u32)i, "array write");
    }

    // Force several commit grains.
    iz big_len = 1 << 20;
    u8* big = push_bytes(a, big_len);
    check(big != nullptr, "large push");
    mem_set(big, 0xAB, big_len);
    check(big[0] == 0xAB && big[big_len - 1] == 0xAB, "committed memory writable");
    check(a->committed <= a->cap, "committed capacity");

    iz pos = arena_pos(a);
    {
        ScratchGuard guard{a};
        push_array(a, u64, 4096);
        check(arena_pos(a) > pos, "scratch allocation");
    }
    check(arena_pos(a) == pos, "scratch restore");

    Str cloned = str_clone(a, "cloned");
    check(cloned == "cloned", "clone");

    Str joined = str_join(a, "dir", "file");
    check(joined == "dir/file", "join");

    Str concatenated = str_concat(a, "foo", "bar");
    check(concatenated == "foobar", "concat");

    char* cstr = str_to_cstr(a, "abc");
    check(cstr[0] == 'a' && cstr[2] == 'c' && cstr[3] == 0, "to cstr");

    arena_clear(a);
    check(arena_pos(a) == 0, "clear");

    // Small reservation clamps to at least two pages.
    Arena* small = arena_create(0);
    check(small->cap > 0, "small arena");
    u8* small_bytes = push_bytes(small, 4096);
    mem_set(small_bytes, 0x5A, 4096);
    check(small_bytes[4095] == 0x5A, "small arena write");
    arena_destroy(small);

    // Commit grains need not be powers of two.
    iz page = os_page_size();
    Arena* odd_grain = arena_create(1 << 20, page * 3);
    u8* odd_bytes = push_bytes(odd_grain, page * 4);
    mem_set(odd_bytes, 0x3C, page * 4);
    check(odd_bytes[page * 4 - 1] == 0x3C, "non-power-of-two grain");
    arena_destroy(odd_grain);

    arena_destroy(a);
}

int main() {
    test_str();
    test_arena();
    std::println("psx2_base: ok");
    return 0;
}
