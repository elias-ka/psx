#pragma once

#include <concepts>
#include <type_traits>

namespace Common {

template <int BitWidth, std::integral T>
[[nodiscard]] constexpr auto SignExtend(T value) noexcept {
    static_assert(BitWidth > 0 && BitWidth < sizeof(T) * 8,
                  "`bit_width` must be within the size of the type T");
    using SignedT = std::make_signed_t<T>;
    struct {
        SignedT x : BitWidth;
    } s{static_cast<SignedT>(value)};
    return s.x;
}

} // namespace Common
