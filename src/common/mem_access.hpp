#pragma once

#include <cstring>
#include <type_traits>

namespace Common {

template <typename T>
    requires(std::is_trivially_copyable_v<T>)
[[nodiscard]] constexpr T Load(const void* ptr) noexcept {
    T value;
    std::memcpy(&value, ptr, sizeof(T));
    return value;
}

template <typename T>
    requires(std::is_trivially_copyable_v<T>)
constexpr void Store(void* ptr, T value) noexcept {
    std::memcpy(ptr, &value, sizeof(T));
}

} // namespace Common
