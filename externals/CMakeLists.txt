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
	NAME SDL3
	GIT_REPOSITORY https://github.com/libsdl-org/SDL
	GIT_TAG 	     release-3.4.20
  OPTIONS
    "SYSTEM ON"
)

add_library(stb INTERFACE)
target_include_directories(stb INTERFACE stb)
