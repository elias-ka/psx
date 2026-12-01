cmake_minimum_required(VERSION 3.24)

project(psx LANGUAGES C CXX)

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

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

include(CTest)

option(PSX_BUILD_SDL "Build the SDL windowed application" ON)
option(PSX_BUILD_JIT "Build the x86-64 R3000 JIT backend" ON)
option(PSX_BUILD_FASTMEM "Build the guest fastmem window" ON)

include(cmake/CompilerWarnings.cmake)
# CPM and externals are always needed: logging is part of the core library, so
# even a build with SDL and the JIT disabled fetches spdlog.
include(cmake/CPM.cmake)
add_subdirectory(externals)
add_subdirectory(src)
