#include "common/filesystem.hpp"

#include <spdlog/spdlog.h>

#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

#include "common/types.hpp"

namespace Common::FS {

std::optional<std::vector<u8>> ReadBinaryFile(const std::filesystem::path& file) {
    std::ifstream ifs(file, std::ios::binary | std::ios::ate);
    if (!ifs) {
        spdlog::error("{}: Failed to open file '{}'", __func__, file.string());
        return {};
    }
    const auto file_size = ifs.tellg();
    if (file_size < 0) {
        spdlog::error("{}: Failed to determine file '{}' size", __func__, file.string());
        return {};
    }
    std::vector<u8> buffer(static_cast<size_t>(file_size));
    ifs.seekg(0);
    ifs.read(reinterpret_cast<char*>(buffer.data()), file_size);
    return buffer;
}

} // namespace Common::FS
