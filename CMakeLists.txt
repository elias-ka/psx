cmake_minimum_required(VERSION 3.24)

project(psx)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
  message(
      FATAL_ERROR
      "In-source builds are not supported."
      "Please create a separate build directory."
  )
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

if("${CMAKE_BUILD_TYPE}" STREQUAL "")
  message(STATUS "No build type selected, defaulting to RelWithDebInfo.")
  set(CMAKE_BUILD_TYPE "RelWithDebInfo")
endif()

include(cmake/CompilerWarnings.cmake)
include(cmake/CPM.cmake)

add_subdirectory(externals)
include_directories(src)

set(COMMON_SRC
  "src/common/defs.hpp"
  "src/common/filesystem.hpp"
  "src/common/filesystem.cpp"
  "src/common/mem_access.hpp"
  "src/common/bit_ops.hpp"
  "src/common/types.hpp"
  "src/common/variant_helper.hpp"
)

set(CORE_SRC
  "src/core/mips/interpreter.hpp"
  "src/core/mips/interpreter.cpp"
  "src/core/bios.hpp"
  "src/core/bios.cpp"
  "src/core/dma.hpp"
  "src/core/dma.cpp"
  "src/core/gpu/command_fifo.hpp"
  "src/core/gpu/gpu.hpp"
  "src/core/gpu/gpu.cpp"
  "src/core/gpu/registers.hpp"
  "src/core/system.hpp"
  "src/core/system.cpp"
)

add_executable(psx
  ${COMMON_SRC}
  ${CORE_SRC}
  "src/main.cpp"
  "externals/dolphin/BitField.h"
  # "externals/stb/stb_image_write.h"
)

target_compile_options(psx PRIVATE
  $<$<COMPILE_LANGUAGE:CXX>:${PSX_WARNINGS_CXX}>
)

target_link_libraries(psx PRIVATE fmt::fmt spdlog::spdlog glm::glm SDL3::SDL3)
include_directories(externals)
