#pragma once

#include <array>
#include <filesystem>
#include <optional>
#include <vector>

#include "common/defs.hpp"
#include "common/types.hpp"

namespace Core::Bios {

struct Image {
  std::vector<u8> data;
};

[[nodiscard]] std::optional<Image> FromFile(const std::filesystem::path& file);

__pragma(pack(push, 1));
struct ExeHeader {
  std::array<char, 8> ascii_id;         // "PS-X EXE"
  std::array<char, 8> pad;              // Zerofill
  u32 initial_pc;                       // Initial program counter
  u32 initial_r28;                      // Initial GP/R28
  u32 exe_load_address;                 // Address in RAM where EXE is loaded
  u32 exe_size;                         // Size of EXE
  u32 data_section_start;               // Start of data section
  u32 data_section_size;                // Size of data section
  u32 bss_section_start;                // Start of BSS section
  u32 bss_section_size;                 // Size of BSS section
  u32 initial_sp_base;                  // Initial SP/R29 & FP/R30 Base
  u32 initial_sp_offset;                // Initial SP/R29 & FP/R30 Offset
  std::array<u32, 5> reserved;          // Reserved for A(43h) Function
  std::array<char, 0x7B4> ascii_marker; // ASCII Marker
};
__pragma(pack(pop));
static_assert(sizeof(ExeHeader) == 2048);
static_assert(std::is_trivially_copyable_v<ExeHeader>);
static_assert(std::is_standard_layout_v<ExeHeader>);

} // namespace Core::Bios
