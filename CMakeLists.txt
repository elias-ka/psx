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
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)

if("${CMAKE_BUILD_TYPE}" STREQUAL "")
  message(STATUS "No build type selected, defaulting to RelWithDebInfo.")
  set(CMAKE_BUILD_TYPE "RelWithDebInfo")
endif()

include(cmake/CPM.cmake)

add_subdirectory(externals)
include_directories(src)

# https://github.com/lefticus/cppbestpractices/blob/master/02-Use_the_Tools_Available.md
set(MSVC_WARNINGS
    /W4 # Baseline reasonable warnings
    /w14242 # 'identifier': conversion from 'type1' to 'type2', possible loss of data
    /w14254 # 'operator': conversion from 'type1:field_bits' to 'type2:field_bits', possible loss of data
    /w14263 # 'function': member function does not override any base class virtual member function
    /w14265 # 'classname': class has virtual functions, but destructor is not virtual instances of this class may not
            # be destructed correctly
    /w14287 # 'operator': unsigned/negative constant mismatch
    /we4289 # nonstandard extension used: 'variable': loop control variable declared in the for-loop is used outside
            # the for-loop scope
    /w14296 # 'operator': expression is always 'boolean_value'
    /w14311 # 'variable': pointer truncation from 'type1' to 'type2'
    /w14545 # expression before comma evaluates to a function which is missing an argument list
    /w14546 # function call before comma missing argument list
    /w14547 # 'operator': operator before comma has no effect; expected operator with side-effect
    /w14549 # 'operator': operator before comma has no effect; did you intend 'operator'?
    /w14555 # expression has no effect; expected expression with side- effect
    /w14619 # pragma warning: there is no warning number 'number'
    /w14640 # Enable warning on thread un-safe static member initialization
    /w14826 # Conversion from 'type1' to 'type2' is sign-extended. This may cause unexpected runtime behavior.
    /w14905 # wide string literal cast to 'LPSTR'
    /w14906 # string literal cast to 'LPWSTR'
    /w14928 # illegal copy-initialization; more than one user-defined conversion has been implicitly applied
    /permissive- # standards conformance mode for MSVC compiler.
)

set(CLANG_WARNINGS
    -Wall
    -Wextra # reasonable and standard
    -Wshadow # warn the user if a variable declaration shadows one from a parent context
    -Wnon-virtual-dtor # warn the user if a class with virtual functions has a non-virtual destructor.
    -Wold-style-cast # warn for c-style casts
    -Wcast-align # warn for potential performance problem casts
    -Wunused # warn on anything being unused
    -Woverloaded-virtual # warn if you overload (not override) a virtual function
    -Wpedantic # warn if non-standard C++ is used
    -Wconversion # warn on type conversions that may lose data
    -Wsign-conversion # warn on sign conversions
    -Wnull-dereference # warn if a null dereference is detected
    -Wdouble-promotion # warn if float is implicit promoted to double
    -Wformat=2 # warn on security issues around functions that format output (ie printf)
    -Wimplicit-fallthrough # warn on statements that fallthrough without an explicit annotation
)

if(MSVC)
  set(PSX_WARNINGS_CXX ${MSVC_WARNINGS})
elseif(CMAKE_CXX_COMPILER_ID MATCHES "^(Clang|GNU)$")
  set(PSX_WARNINGS_CXX ${CLANG_WARNINGS})
else()
  message(AUTHOR_WARNING "No compiler warnings set for CXX compiler: '${CMAKE_CXX_COMPILER_ID}'")
endif()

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
  "src/core/gpu.hpp"
  "src/core/gpu.cpp"
  "src/core/system.hpp"
  "src/core/system.cpp"
)

add_executable(psx
  ${COMMON_SRC}
  ${CORE_SRC}
  "src/main.cpp"
  "externals/dolphin/BitField.h"
  "externals/stb/stb_image_write.h"
)

target_compile_options(psx PRIVATE
  $<$<COMPILE_LANGUAGE:CXX>:${PSX_WARNINGS_CXX}>
)

target_link_libraries(psx PRIVATE fmt::fmt spdlog::spdlog glm::glm SDL3::SDL3)
include_directories(externals)
