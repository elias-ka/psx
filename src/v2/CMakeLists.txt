# CMake adds /EHsc by default; drop it here so /EHs-c- below is not a
# command-line override. This scoped change only affects src/v2 targets.
if(MSVC)
    string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
endif()

if(WIN32)
    set(PSX2_PLATFORM_SOURCE "win32_base.cpp")
elseif(UNIX)
    set(PSX2_PLATFORM_SOURCE "posix_base.cpp")
else()
    message(FATAL_ERROR "psx2: unsupported platform")
endif()

add_library(psx2_base STATIC
    "base.h"
    "base.cpp"
    ${PSX2_PLATFORM_SOURCE}
)

target_compile_features(psx2_base PUBLIC cxx_std_23)
target_include_directories(psx2_base PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")

# v2 is deliberately C-style; C-style casts are part of the convention.
set(PSX2_WARNINGS_CXX ${PSX_WARNINGS_CXX})
list(REMOVE_ITEM PSX2_WARNINGS_CXX -Wold-style-cast)

function(psx2_set_compile_options target)
    target_compile_options(${target} PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:${PSX2_WARNINGS_CXX}>
        $<$<CXX_COMPILER_ID:MSVC>:/EHs-c->
        $<$<CXX_COMPILER_ID:MSVC>:/GR->
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-fno-exceptions>
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-fno-rtti>
    )
endfunction()

psx2_set_compile_options(psx2_base)

add_executable(psx2
    "main.cpp"
)

target_link_libraries(psx2 PRIVATE psx2_base)
psx2_set_compile_options(psx2)

if(BUILD_TESTING)
    add_executable(psx2_test
        "test_base.cpp"
    )

    target_link_libraries(psx2_test PRIVATE psx2_base)
    psx2_set_compile_options(psx2_test)

    add_test(NAME psx2_base COMMAND psx2_test)
endif()
