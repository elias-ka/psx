#pragma once

namespace Common {

template <typename... Ts>
struct Overloads : Ts... {
    using Ts::operator()...;
};

} // namespace Common
