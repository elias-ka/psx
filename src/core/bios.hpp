#pragma once

#include <cstring>
#include <filesystem>
#include <optional>
#include <vector>

#include "common/types.hpp"

namespace Core::BIOS {

enum : u32 {
    BASE = 0x1FC00000,
    SIZE = 0x80000,
};

struct Image {
    std::vector<u8> data;
};

[[nodiscard]] std::optional<Image> FromFile(const std::filesystem::path& file);

} // namespace Core::BIOS
