set(BUILD_SHARED_LIBS OFF)
set(BUILD_TESTING OFF)

set_directory_properties(PROPERTIES
  EXCLUDE_FROM_ALL ON
  SYSTEM ON
)

if(MSVC)
  add_definitions(-D_CRT_SECURE_NO_WARNINGS)
endif()

if(PSX_BUILD_SDL)
  CPMAddPackage(
  	NAME SDL3
  	GIT_REPOSITORY https://github.com/libsdl-org/SDL
  	GIT_TAG 	     release-3.4.20
    OPTIONS
      "SYSTEM ON"
  )
endif()

if(PSX_BUILD_JIT)
  # Pinned commit: asmjit does not publish release tags. Only the assembler and
  # JIT allocator are needed; the builder, compiler, and instruction
  # introspection are disabled to keep the dependency small.
  CPMAddPackage(
    NAME asmjit
    GIT_REPOSITORY https://github.com/asmjit/asmjit
    GIT_TAG c5e044a02494a0f01c2399940b7cd50e59880d67
    OPTIONS
      "ASMJIT_STATIC ON"
      "ASMJIT_NO_BUILDER ON"
      "ASMJIT_NO_COMPILER ON"
      "ASMJIT_NO_INTROSPECTION ON"
      "ASMJIT_NO_FOREIGN ON"
      "ASMJIT_TEST OFF"
  )
endif()

add_library(stb INTERFACE)
target_include_directories(stb INTERFACE stb)
