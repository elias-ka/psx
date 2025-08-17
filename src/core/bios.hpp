#pragma once

#include <filesystem>
#include <optional>
#include <vector>

#include "common/types.hpp"

namespace Core::BIOS {

struct Image {
    std::vector<u8> data;
};

[[nodiscard]] std::optional<Image> FromFile(const std::filesystem::path& file);

} // namespace Core::BIOS
