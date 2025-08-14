set(BUILD_SHARED_LIBS OFF)
set(BUILD_TESTING OFF)

set_directory_properties(PROPERTIES
  EXCLUDE_FROM_ALL ON
  SYSTEM ON
)

if(MSVC)
  add_definitions(-D_CRT_SECURE_NO_WARNINGS)
endif()

if(NOT TARGET fmt::fmt)
    add_subdirectory(fmt)
endif()

if(NOT TARGET spdlog::spdlog)
  add_subdirectory(spdlog)
endif()
