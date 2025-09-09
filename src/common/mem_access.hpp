#pragma once

#include <bit>
#include <cstddef>
#include <cstring>
#include <type_traits>

namespace Common {

template <typename T>
    requires(std::is_trivially_copyable_v<T>)
[[nodiscard]] constexpr T Load(const void* ptr) noexcept {
    std::byte tmp[sizeof(T)];
    std::memcpy(&tmp, ptr, sizeof(T));
    return std::bit_cast<T>(tmp);
}

template <typename T>
    requires(std::is_trivially_copyable_v<T>)
constexpr void Store(void* ptr, T value) noexcept {
    std::memcpy(ptr, &value, sizeof(T));
}

} // namespace Common
