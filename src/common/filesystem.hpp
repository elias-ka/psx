#pragma once

#include <filesystem>
#include <optional>
#include <vector>

#include "common/types.hpp"

namespace Common::FS {

[[nodiscard]] std::optional<std::vector<u8>>
ReadBinaryFile(const std::filesystem::path& file);

} // namespace Common::FS
