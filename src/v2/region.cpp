#include "region.h"

// Case-insensitive substring test. The marker is ASCII in the executable
// header, so folding A-Z is enough. ps1_docs/cdr/cdromfileformats/executables.md
static bool contains_fold(Str haystack, Str needle) {
    if (needle.len <= 0 || haystack.len < needle.len) {
        return false;
    }
    iz last = haystack.len - needle.len;
    for (iz i = 0; i <= last; i++) {
        iz j = 0;
        while (j < needle.len) {
            u8 a = (u8)haystack.data[i + j];
            u8 b = (u8)needle.data[j];
            if (a >= 'A' && a <= 'Z') {
                a = (u8)(a + 32);
            }
            if (b >= 'A' && b <= 'Z') {
                b = (u8)(b + 32);
            }
            if (a != b) {
                break;
            }
            j++;
        }
        if (j == needle.len) {
            return true;
        }
    }
    return false;
}

ConsoleRegion region_from_exe(Str exe_data, ConsoleRegion fallback) {
    constexpr iz HEADER_SIZE = 0x800;
    constexpr iz MARKER_OFFSET = 0x4C;
    if (exe_data.len < HEADER_SIZE) {
        return fallback;
    }

    Str marker{exe_data.data + MARKER_OFFSET, HEADER_SIZE - MARKER_OFFSET};
    if (contains_fold(marker, str_from_cstr("for Europe area"))) {
        return ConsoleRegion::Europe;
    }
    if (contains_fold(marker, str_from_cstr("for Japan area"))) {
        return ConsoleRegion::Japan;
    }
    if (contains_fold(marker, str_from_cstr("for North America area"))) {
        return ConsoleRegion::America;
    }
    return fallback;
}

ConsoleRegion region_from_bios(Str bios_data, ConsoleRegion fallback) {
    // 0xBFC7FF32 in the KSEG1 BIOS window, i.e. file offset 0x7FF32.
    constexpr iz VERSION_OFFSET = 0x7FF32;
    constexpr iz VERSION_WINDOW = 0x40;
    if (bios_data.len <= VERSION_OFFSET) {
        return fallback;
    }

    iz available = bios_data.len - VERSION_OFFSET;
    iz window_len = available < VERSION_WINDOW ? available : VERSION_WINDOW;
    Str window{bios_data.data + VERSION_OFFSET, window_len};
    Str prefix = "System ROM Version ";
    if (!str_starts_with(window, prefix)) {
        return fallback;
    }

    // "3.0 01/06/97 E\0": the region letter is the last non-space byte before
    // the terminator. ps1_docs/kernelbios/versions.md
    Str rest = str_cut_head(window, prefix.len);
    iz end = 0;
    while (end < rest.len && rest.data[end] != '\0') {
        end++;
    }
    rest = str_trim_right(str_take_head(rest, end));
    if (rest.len == 0) {
        return fallback;
    }

    switch (rest.data[rest.len - 1]) {
    case 'A':
        return ConsoleRegion::America;
    case 'E':
        return ConsoleRegion::Europe;
    case 'J':
        return ConsoleRegion::Japan;
    default:
        return fallback;
    }
}

char const* region_name(ConsoleRegion region) {
    switch (region) {
    case ConsoleRegion::Europe:
        return "Europe";
    case ConsoleRegion::Japan:
        return "Japan";
    default:
        return "America";
    }
}
