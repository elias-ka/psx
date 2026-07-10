#pragma once

#include <array>
#include <cassert>
#include <cstddef>

#include "common/types.hpp"

namespace Core::Gpu {

class CommandFifo {
public:
    static constexpr size_t MAX_SIZE = 16;

    CommandFifo() = default;
    ~CommandFifo() = default;

    CommandFifo(const CommandFifo&) = delete;
    CommandFifo& operator=(const CommandFifo&) = delete;

    CommandFifo(CommandFifo&&) noexcept = default;
    CommandFifo& operator=(CommandFifo&&) noexcept = default;

    [[nodiscard]] constexpr bool IsEmpty() const noexcept { return m_read_index == m_write_index; }

    [[nodiscard]] constexpr bool IsFull() const noexcept { return Size() == MAX_SIZE; }

    [[nodiscard]] constexpr size_t Size() const noexcept { return m_write_index - m_read_index; }

    [[nodiscard]] constexpr u32 Peek() const {
        assert(not IsEmpty());
        return m_buf[m_read_index % MAX_SIZE];
    }

    constexpr void Push(u32 value) {
        assert(not IsFull());
        m_buf[m_write_index++ % MAX_SIZE] = value;
    }

    constexpr u32 Pop() {
        assert(not IsEmpty());
        return m_buf[m_read_index++ % MAX_SIZE];
    }

    constexpr void Clear() noexcept {
        m_read_index = 0;
        m_write_index = 0;
    }

private:
    std::array<u32, MAX_SIZE> m_buf{};
    u8 m_read_index{};
    u8 m_write_index{};
};

} // namespace Core::Gpu
