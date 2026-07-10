#include "core/bios.hpp"

#include <spdlog/spdlog.h>

#include <filesystem>
#include <optional>

#include "common/filesystem.hpp"
#include "core/system.hpp"

namespace Core::Bios {

std::optional<Image> CreateFromFile(const std::filesystem::path& file) {
    const auto file_size = std::filesystem::file_size(file);
    if (file_size != BIOS_SIZE) {
        spdlog::error("Invalid BIOS file size {}K, expected 512K", file_size / 1024);
        return {};
    }
    const auto data = Common::Fs::ReadBinaryFile(file);
    if (!data) {
        return {};
    }
    return Image{*data};
}

} // namespace Core::Bios
