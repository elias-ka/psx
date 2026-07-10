#pragma once

#include <cstring>
#include <type_traits>

namespace Common {

template <typename T>
    requires(std::is_trivially_copyable_v<T>)
[[nodiscard]] constexpr T Load(const void* ptr) noexcept {
    T result;
    std::memcpy(&result, ptr, sizeof(T));
    return result;
}

template <typename T>
    requires(std::is_trivially_copyable_v<T>)
constexpr void Store(void* ptr, T value) noexcept {
    std::memcpy(ptr, &value, sizeof(T));
}

} // namespace Common
