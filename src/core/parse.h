#pragma once

#include "base.h"

#include <charconv>
#include <system_error>

// Fail-closed numeric option parsing. std::from_chars rejects leading
// whitespace and trailing characters; the explicit sign check keeps unsigned
// options from accepting "+1" or "-1". See the platform/host-cli spec.

[[nodiscard]] inline bool parse_u64(Str text, u64* out) {
    if (!out || text.len <= 0) {
        return false;
    }
    if (text.data[0] == '+' || text.data[0] == '-') {
        return false;
    }
    u64 value = 0;
    char const* first = text.data;
    char const* last = text.data + text.len;
    auto [end, ec] = std::from_chars(first, last, value, 10);
    if (ec != std::errc{} || end != last) {
        return false;
    }
    *out = value;
    return true;
}

[[nodiscard]] inline bool parse_u32(Str text, u32* out) {
    u64 value = 0;
    if (!parse_u64(text, &value) || value > 0xFFFFFFFFull) {
        return false;
    }
    *out = (u32)value;
    return true;
}

[[nodiscard]] inline bool parse_u32_range(Str text, u32 minimum, u32 maximum, u32* out) {
    u32 value = 0;
    if (!parse_u32(text, &value) || value < minimum || value > maximum) {
        return false;
    }
    *out = value;
    return true;
}

[[nodiscard]] inline bool parse_i32_range(Str text, s32 minimum, s32 maximum, s32* out) {
    if (!out || text.len <= 0 || text.data[0] == '+') {
        return false;
    }
    s32 value = 0;
    char const* first = text.data;
    char const* last = text.data + text.len;
    auto [end, ec] = std::from_chars(first, last, value, 10);
    if (ec != std::errc{} || end != last || value < minimum || value > maximum) {
        return false;
    }
    *out = value;
    return true;
}
