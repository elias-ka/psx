set(BUILD_SHARED_LIBS OFF)
set(BUILD_TESTING OFF)

set_directory_properties(PROPERTIES
  EXCLUDE_FROM_ALL ON
  SYSTEM ON
)

if(MSVC)
  add_definitions(-D_CRT_SECURE_NO_WARNINGS)
endif()

CPMAddPackage(
  NAME fmt
  GIT_REPOSITORY https://github.com/fmtlib/fmt
  GIT_TAG        407c905e45ad75fc29bf0f9bb7c5c2fd3475976f # 12.1.0
  OPTIONS
    "SYSTEM ON"
)

CPMAddPackage(
  NAME spdlog
  GIT_REPOSITORY https://github.com/gabime/spdlog
  GIT_TAG        v1.16.0
  OPTIONS
    "SYSTEM ON"
)

CPMAddPackage(
	NAME glm
	GIT_REPOSITORY https://github.com/g-truc/glm
	GIT_TAG 	     1.0.2
  OPTIONS
    "SYSTEM ON"
)

CPMAddPackage(
	NAME SDL3
	GIT_REPOSITORY https://github.com/libsdl-org/SDL
	GIT_TAG 	     release-3.2.26
  OPTIONS
    "SYSTEM ON"
)

add_library(stb INTERFACE)
target_include_directories(stb INTERFACE stb)
