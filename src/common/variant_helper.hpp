#pragma once

#include <variant>

namespace Common {

template <typename... Ts>
struct Overloads : Ts... {
    using Ts::operator()...;
};

template <typename V, typename... Fs>
decltype(auto) Match(V&& v, Fs&&... fs) {
    return std::visit(Overloads{std::forward<Fs>(fs)...}, std::forward<V>(v));
}

} // namespace Common
