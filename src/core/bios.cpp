#include "core/bios.hpp"

#include <spdlog/spdlog.h>

#include <cstring>
#include <optional>

#include "common/filesystem.hpp"

namespace Core::BIOS {

std::optional<Image> FromFile(const std::filesystem::path& file) {
    const auto file_size = std::filesystem::file_size(file);
    if (file_size != BIOS::SIZE) {
        spdlog::error("Invalid BIOS file size {}K, expected 512K", file_size / 1024);
        return {};
    }
    const auto data = Common::FS::ReadBinaryFile(file);
    if (!data) {
        return {};
    }
    return Image{*data};
}

} // namespace Core::BIOS
