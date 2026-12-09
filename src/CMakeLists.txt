# CMake adds /EHsc by default; drop it here so /EHs-c- below is not a
# command-line override. This scoped change only affects src targets.
if(MSVC)
    string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
endif()

if(WIN32)
    set(PSX_PLATFORM_SOURCE "core/win32_base.cpp")
elseif(UNIX)
    set(PSX_PLATFORM_SOURCE "core/posix_base.cpp")
else()
    message(FATAL_ERROR "psx: unsupported platform")
endif()

# The emulator is deliberately C-style; C-style casts are part of the convention.
set(PSX_WARNINGS_CXX ${PSX_WARNINGS_CXX})
list(REMOVE_ITEM PSX_WARNINGS_CXX -Wold-style-cast)

function(psx_set_compile_options target)
    # Release optimization is a target property, not a preset or cache one, so
    # an emptied CMAKE_*_FLAGS_RELEASE cannot silently build /Od. Each compiler
    # gets its speed level and nothing architecture- or OS-specific: no
    # -march/-mtune, /arch, or fast-math. Paired psx_bench runs (BENCHMARK.md,
    # "Compiler flag exploration") kept -O2: MSVC /Ox /Ob3 did not reproducibly
    # beat it on the scheduled/JIT/raster paths, /fp:fast and -ffast-math have
    # no hot float code to speed up, and Clang -O3 was several times slower.
    target_compile_options(${target} PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:${PSX_WARNINGS_CXX}>
        $<$<CXX_COMPILER_ID:MSVC>:/EHs-c->
        $<$<CXX_COMPILER_ID:MSVC>:/GR->
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-fno-exceptions>
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-fno-rtti>
        $<$<AND:$<CONFIG:Release>,$<CXX_COMPILER_ID:MSVC>>:/O2>
        $<$<AND:$<CONFIG:Release>,$<CXX_COMPILER_ID:MSVC>>:/Ob2>
        $<$<AND:$<CONFIG:Release>,$<NOT:$<CXX_COMPILER_ID:MSVC>>>:-O2>
        $<$<CONFIG:Release>:-DNDEBUG>
        # Warnings-as-errors is a target property like the optimization flags
        # above: the Release presets turn PSX_WERROR on, so CI/release builds
        # fail on a warning instead of letting it pass silently, while a local
        # `-DPSX_WERROR=OFF` build still reports the same warnings.
        $<$<AND:$<BOOL:${PSX_WERROR}>,$<CXX_COMPILER_ID:MSVC>>:/WX>
        # C4530 fires from the standard library's own headers (pulled in via
        # spdlog) under /EHs-c-; it is not a warning about our code, so the
        # warnings-as-errors configuration demotes just that one.
        $<$<AND:$<BOOL:${PSX_WERROR}>,$<CXX_COMPILER_ID:MSVC>>:/wd4530>
        $<$<AND:$<BOOL:${PSX_WERROR}>,$<NOT:$<CXX_COMPILER_ID:MSVC>>>:-Werror>
    )
    # Link-time optimization for the emulator and its tests only. Third-party
    # dependencies are deliberately left out: building SDL with /GL adds minutes
    # to a clean build for no measurable gain in the emulator's hot paths.
    set_property(TARGET ${target} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
    set_property(TARGET ${target} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELWITHDEBINFO TRUE)
endfunction()

# Foundation and emulated hardware. No SDL3, no window, no debug endpoint.
add_library(psx_core STATIC
    "core/base.h"
    "core/base.cpp"
    "core/guest_window.h"
    "core/log.h"
    "core/log.cpp"
    "core/log_file_sink.h"
    "core/log_file_sink.cpp"
    "core/parse.h"
    "core/pch.h"
    "core/str_format.h"
    ${PSX_PLATFORM_SOURCE}
    "emulator/block_cache.h"
    "emulator/block_cache.cpp"
    "emulator/bus.h"
    "emulator/bus.cpp"
    "emulator/cdrom.h"
    "emulator/cdrom.cpp"
    "emulator/color.h"
    "emulator/cpu.h"
    "emulator/cpu.cpp"
    "emulator/disc.h"
    "emulator/disc.cpp"
    "emulator/dma.h"
    "emulator/dma.cpp"
    "emulator/fastmem_mode.h"
    "emulator/gpu.h"
    "emulator/gpu.cpp"
    "emulator/gte.h"
    "emulator/gte.cpp"
    "emulator/interrupts.h"
    "emulator/interrupts.cpp"
    "emulator/jit_mode.h"
    "emulator/machine.h"
    "emulator/machine.cpp"
    "emulator/mdec.h"
    "emulator/mdec.cpp"
    "emulator/memory_card.h"
    "emulator/memory_card.cpp"
    "emulator/mips_disasm.h"
    "emulator/mips_disasm.cpp"
    "emulator/pad.h"
    "emulator/raster.h"
    "emulator/raster.cpp"
    "emulator/region.h"
    "emulator/region.cpp"
    "emulator/sideload.h"
    "emulator/sideload.cpp"
    "emulator/sio0.h"
    "emulator/sio0.cpp"
    "emulator/sio1.h"
    "emulator/sio1.cpp"
    "emulator/spu.h"
    "emulator/spu.cpp"
    "emulator/timers.h"
    "emulator/timers.cpp"
    "emulator/trace_dev.h"
    "emulator/trace_dev.cpp"
    "emulator/tty.h"
    "emulator/tty.cpp"
)

target_compile_features(psx_core PUBLIC cxx_std_23)
target_link_libraries(psx_core PUBLIC spdlog::spdlog)
if(PSX_BUILD_FASTMEM)
    target_compile_definitions(psx_core PUBLIC PSX_ENABLE_FASTMEM=1)
else()
    target_compile_definitions(psx_core PUBLIC PSX_ENABLE_FASTMEM=0)
endif()
target_include_directories(psx_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/core"
    "${CMAKE_CURRENT_SOURCE_DIR}/emulator"
)
if(MSVC)
    target_compile_definitions(psx_core PUBLIC _CRT_SECURE_NO_WARNINGS)
endif()
if(WIN32)
    target_link_libraries(psx_core PUBLIC ws2_32)
endif()
psx_set_compile_options(psx_core)

# Standard-library precompiled header. pch.h is intentionally free of project
# and platform headers so editing a device header does not rebuild every TU.
target_precompile_headers(psx_core PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/core/pch.h")

# Optional host-code backend. Kept separate so psx_core and the unit tests do
# not include asmjit headers or inherit its build flags.
if(PSX_BUILD_JIT)
    add_library(psx_jit STATIC
        "emulator/jit.h"
        "emulator/jit_x64.cpp"
    )
    target_link_libraries(psx_jit PUBLIC psx_core asmjit::asmjit)
    psx_set_compile_options(psx_jit)
endif()

# Host layer: shared options and session, debug server and state, agent
# protocol. No window; the frontends own SDL.
add_library(psx_host STATIC
    "platform/agent_protocol.h"
    "platform/agent_protocol.cpp"
    "platform/debug_server.h"
    "platform/debug_server.cpp"
    "platform/debug_state.h"
    "platform/debug_state.cpp"
    "platform/debug_state_schema.inc"
    "platform/host_frontend.h"
    "platform/launch.h"
    "platform/launch.cpp"
    "platform/options.h"
    "platform/options.cpp"
    "platform/session.h"
    "platform/session.cpp"
    "platform/settings.h"
    "platform/settings.cpp"
    "platform/rsp.h"
    "platform/rsp.cpp"
    "platform/stb_image_write_impl.cpp"
)
target_include_directories(psx_host PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/platform"
    "${CMAKE_BINARY_DIR}/generated"
)
target_include_directories(psx_host PRIVATE "${CMAKE_SOURCE_DIR}/externals/stb")
target_link_libraries(psx_host PUBLIC psx_core)
psx_set_compile_options(psx_host)
if(PSX_BUILD_JIT)
    target_link_libraries(psx_host PUBLIC psx_jit)
    target_compile_definitions(psx_host PUBLIC PSX_ENABLE_JIT=1)
endif()

# Manifest parsing and the PS-EXE test boot loop used by the ROM runners.
add_library(psx_testing STATIC
    "tests/runner.h"
    "tests/runner.cpp"
    "tests/test_harness.h"
    "tests/test_harness.cpp"
)
target_include_directories(psx_testing PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/tests"
)
target_link_libraries(psx_testing PUBLIC psx_core)
psx_set_compile_options(psx_testing)

# Debug-state schema check: regenerate the schema into a temporary file and
# compare it with the committed output. Registered as a ctest test (when a
# clang++ is available to drive the generator) so a stale
# debug_state_schema.inc fails `ctest -R psx` instead of passing silently;
# the custom target remains for running it on demand.
find_program(PSX_DEBUG_PYTHON NAMES python python3)
find_program(PSX_DEBUG_CLANGXX NAMES clang++)
if(PSX_DEBUG_PYTHON AND PSX_DEBUG_CLANGXX)
    add_custom_target(psx_debug_state_check
        COMMAND "${PSX_DEBUG_PYTHON}" "${CMAKE_SOURCE_DIR}/tools/gen_debug_state.py"
                --check --clang "${PSX_DEBUG_CLANGXX}"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Checking generated debug state schema"
    )
    if(BUILD_TESTING)
        add_test(NAME psx_debug_state_schema
            COMMAND "${PSX_DEBUG_PYTHON}" "${CMAKE_SOURCE_DIR}/tools/gen_debug_state.py"
                    --check --clang "${PSX_DEBUG_CLANGXX}"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    endif()
endif()

add_executable(psx_cli
    "cli/main.cpp"
)
target_link_libraries(psx_cli PRIVATE psx_host)
psx_set_compile_options(psx_cli)

if(PSX_BUILD_SDL)
    add_executable(psx
        "app/main.cpp"
        "app/frontend_sdl.h"
        "app/frontend_sdl.cpp"
        "app/ui.h"
        "app/ui.cpp"
    )
    target_link_libraries(psx PRIVATE psx_host SDL3::SDL3 imgui)
    psx_set_compile_options(psx)

    # The shell font travels with the binary so the interface looks the same on
    # every machine. See externals/fonts/OFL.txt.
    add_custom_command(TARGET psx POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:psx>/fonts"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_SOURCE_DIR}/externals/fonts/Inter-Regular.ttf"
                "$<TARGET_FILE_DIR:psx>/fonts/Inter-Regular.ttf"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_SOURCE_DIR}/externals/fonts/Inter-SemiBold.ttf"
                "$<TARGET_FILE_DIR:psx>/fonts/Inter-SemiBold.ttf"
        COMMENT "Copying the shell fonts"
    )
endif()

add_executable(psx_dbg
    "tools/debug_client.cpp"
)
target_link_libraries(psx_dbg PRIVATE psx_host)
psx_set_compile_options(psx_dbg)

if(BUILD_TESTING)
    add_executable(psx_test
        "tests/test_base.cpp"
    )

    target_link_libraries(psx_test PRIVATE psx_host psx_testing)
    psx_set_compile_options(psx_test)

    add_test(NAME psx_base COMMAND psx_test)
    add_test(NAME psx_cli_budget_trailing COMMAND psx_test_cpu --budget 1000x)
    add_test(NAME psx_cli_budget_negative COMMAND psx_test_cpu --budget -1)
    add_test(NAME psx_cli_manifest_missing COMMAND psx_test_cpu --manifest)
    add_test(NAME psx_cli_unknown COMMAND psx_test_cpu --bogus)
    add_test(NAME psx_cli_help COMMAND psx_cli --help)
    add_test(NAME psx_cli_version COMMAND psx_cli --version)
    add_test(NAME psx_cli_rejects_window_option COMMAND psx_cli --scale 2)
    add_test(NAME psx_cli_rejects_vsync COMMAND psx_cli --no-vsync)
    if(PSX_BUILD_SDL)
        add_test(NAME psx_app_scale_range COMMAND psx --scale 9)
        add_test(NAME psx_app_help COMMAND psx --help)
        add_test(NAME psx_app_version COMMAND psx --version)
        add_test(NAME psx_app_vsync_flag COMMAND psx --no-vsync --version)
        set_tests_properties(psx_app_scale_range PROPERTIES WILL_FAIL TRUE)
    endif()
    set_tests_properties(psx_cli_budget_trailing psx_cli_budget_negative
                         psx_cli_manifest_missing psx_cli_unknown
                         psx_cli_rejects_window_option psx_cli_rejects_vsync
                         PROPERTIES WILL_FAIL TRUE)
endif()

add_executable(psx_test_cpu
    "tests/cpu_test_runner.cpp"
)

target_link_libraries(psx_test_cpu PRIVATE psx_testing)
psx_set_compile_options(psx_test_cpu)
if(PSX_BUILD_JIT)
    target_link_libraries(psx_test_cpu PRIVATE psx_jit)
    target_compile_definitions(psx_test_cpu PRIVATE PSX_ENABLE_JIT=1)
endif()

add_executable(psx_test_peterlemon
    "tests/peterlemon_runner.cpp"
)

target_link_libraries(psx_test_peterlemon PRIVATE psx_testing)
psx_set_compile_options(psx_test_peterlemon)
if(PSX_BUILD_JIT)
    target_link_libraries(psx_test_peterlemon PRIVATE psx_jit)
    target_compile_definitions(psx_test_peterlemon PRIVATE PSX_ENABLE_JIT=1)
endif()

add_executable(psx_bench
    "tools/benchmark.cpp"
)

target_link_libraries(psx_bench PRIVATE psx_core)
psx_set_compile_options(psx_bench)
if(PSX_BUILD_JIT)
    target_link_libraries(psx_bench PRIVATE psx_jit)
    target_compile_definitions(psx_bench PRIVATE PSX_ENABLE_JIT=1)
endif()

add_executable(psx_test_gpu
    "tests/gpu_test_runner.cpp"
    "platform/stb_image_write_impl.cpp"
)

target_link_libraries(psx_test_gpu PRIVATE psx_testing)
target_include_directories(psx_test_gpu SYSTEM PRIVATE "${CMAKE_SOURCE_DIR}/externals/stb")
psx_set_compile_options(psx_test_gpu)
if(PSX_BUILD_JIT)
    target_link_libraries(psx_test_gpu PRIVATE psx_jit)
    target_compile_definitions(psx_test_gpu PRIVATE PSX_ENABLE_JIT=1)
endif()

add_executable(psx_test_spu
    "tests/spu_test_runner.cpp"
)

target_link_libraries(psx_test_spu PRIVATE psx_testing)
psx_set_compile_options(psx_test_spu)
if(PSX_BUILD_JIT)
    target_link_libraries(psx_test_spu PRIVATE psx_jit)
    target_compile_definitions(psx_test_spu PRIVATE PSX_ENABLE_JIT=1)
endif()

if(BUILD_TESTING)
    add_test(NAME psx_test_cpu_help COMMAND psx_test_cpu --help)
    if(EXISTS "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN" AND
       EXISTS "${CMAKE_SOURCE_DIR}/roms/tests/bin/cpu/cop.exe" AND
       EXISTS "${CMAKE_SOURCE_DIR}/roms/tests/JaCzekanski-ps1-tests/gte/test-all/test-all.exe")
        add_test(NAME psx_jaczekanski_cpu COMMAND psx_test_cpu
            --bios "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN"
            --manifest "${CMAKE_SOURCE_DIR}/roms/tests/cpu_tests.txt")
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/roms/tests/peterlemon_cpu_tests.txt")
        add_test(NAME psx_peterlemon_cpu COMMAND psx_test_peterlemon
            --manifest "${CMAKE_SOURCE_DIR}/roms/tests/peterlemon_cpu_tests.txt")
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/roms/tests/gpu_tests.txt")
        add_test(NAME psx_gpu COMMAND psx_test_gpu
            --manifest "${CMAKE_SOURCE_DIR}/roms/tests/gpu_tests.txt")
    endif()
    # BIOS-dependent conformance ROMs boot the kernel before the PS-EXE starts.
    if(EXISTS "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN" AND
       EXISTS "${CMAKE_SOURCE_DIR}/roms/tests/amidog/psxtest_cpu/psxtest_cpu.exe" AND
       EXISTS "${CMAKE_SOURCE_DIR}/roms/tests/amidog_cpu_tests.txt")
        add_test(NAME psx_amidog_cpu COMMAND psx_test_cpu
            --bios "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN"
            --manifest "${CMAKE_SOURCE_DIR}/roms/tests/amidog_cpu_tests.txt"
            --budget 200000000)
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN" AND
       EXISTS "${CMAKE_SOURCE_DIR}/roms/tests/spu_tests.txt")
        add_test(NAME psx_spu_registers COMMAND psx_test_cpu
            --bios "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN"
            --manifest "${CMAKE_SOURCE_DIR}/roms/tests/spu_tests.txt"
            --budget 200000000)
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN" AND
       EXISTS "${CMAKE_SOURCE_DIR}/roms/tests/spu_audio_tests.txt")
        add_test(NAME psx_spu_audio COMMAND psx_test_spu
            --bios "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN"
            --manifest "${CMAKE_SOURCE_DIR}/roms/tests/spu_audio_tests.txt"
            --budget 400000000)
        add_test(NAME psx_spu_host_clock COMMAND psx_test_spu
            --bios "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN"
            --manifest "${CMAKE_SOURCE_DIR}/roms/tests/spu_audio_tests.txt"
            --budget 400000000
            --host-clock)
    endif()
    add_test(NAME psx_test_spu_help COMMAND psx_test_spu --help)
endif()

# Every target shares psx_set_compile_options, so the psx_core PCH artifact is
# reusable. If a future target adds a definition, give it its own PCH instead
# of reusing this one.
foreach(psx_target
        psx_host
        psx_testing
        psx_cli
        psx
        psx_dbg
        psx_test
        psx_test_cpu
        psx_test_peterlemon
        psx_bench
        psx_test_gpu
        psx_test_spu)
    if(TARGET ${psx_target})
        target_precompile_headers(${psx_target} REUSE_FROM psx_core)
    endif()
endforeach()

# Release packaging. Everything the portable archive contains is installed
# under one component; test runners, the benchmark, the debug client, and
# third-party install rules are deliberately outside it, so `cmake --install
# --component psx-release` produces exactly the release file set.
install(TARGETS psx_cli RUNTIME DESTINATION . COMPONENT psx-release)
if(PSX_BUILD_SDL)
    install(TARGETS psx RUNTIME DESTINATION . COMPONENT psx-release)
endif()
install(DIRECTORY "${CMAKE_SOURCE_DIR}/externals/fonts/"
        DESTINATION fonts COMPONENT psx-release
        FILES_MATCHING PATTERN "*.ttf")
install(FILES "${CMAKE_SOURCE_DIR}/README.md"
        DESTINATION . COMPONENT psx-release)
install(FILES "${CMAKE_SOURCE_DIR}/UNLICENSE"
        DESTINATION . COMPONENT psx-release)
install(DIRECTORY "${CMAKE_SOURCE_DIR}/LICENSES/"
        DESTINATION LICENSES COMPONENT psx-release)
