#pragma once

#include <cstdint>
#include <optional>

// NOLINTBEGIN(readability-identifier-naming)
using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;

using s8 = std::int8_t;
using s16 = std::int16_t;
using s32 = std::int32_t;
using s64 = std::int64_t;
// NOLINTEND(readability-identifier-naming)

namespace Common {

struct AddrOffset {
    u32 value;

    explicit AddrOffset(u32 value) : value{value} {}

    constexpr bool operator==(const AddrOffset& other) const = default;
};

template <u32 base, u32 size>
[[nodiscard]] constexpr std::optional<AddrOffset> GetOffsetFromBase(u32 addr) {
    if ((addr >= base) && (addr < base + size)) {
        return AddrOffset{addr - base};
    }
    return {};
}

} // namespace Common
