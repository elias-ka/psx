#pragma once

#include <concepts>
#include <type_traits>

#include "common/defs.hpp"

namespace Common {

template <int bit_width, std::integral T>
[[nodiscard]] FORCE_INLINE constexpr auto SignExtend(T value) noexcept {
  static_assert(bit_width > 0 and bit_width < sizeof(T) * 8,
                "`bit_width` must be within the size of the type T");
  using SignedT = std::make_signed_t<T>;
  struct {
    SignedT x : bit_width;
  } s{static_cast<SignedT>(value)};
  return s.x;
}

} // namespace Common
