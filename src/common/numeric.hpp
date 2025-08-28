#pragma once

#include <concepts>

#include "common/types.hpp"

namespace Common {

template <int bits, std::signed_integral Target = s16>
    requires(bits > 0 && bits < sizeof(Target) * 8)
[[nodiscard]] constexpr Target SignExtend(std::integral auto value) noexcept {
    constexpr auto SIGN_BIT = 1ULL << (bits - 1);
    constexpr auto MASK = (1ULL << bits) - 1;
    const auto masked_value = static_cast<u64>(value) & MASK;

    if (masked_value & SIGN_BIT) {
        return static_cast<Target>(masked_value | ~MASK);
    }

    return static_cast<Target>(masked_value);
}

} // namespace Common
