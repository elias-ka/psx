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
    "agent_protocol.h"
    "agent_protocol.cpp"
    "base.h"
    "base.cpp"
    "block_cache.h"
    "block_cache.cpp"
    "bus.h"
    "bus.cpp"
    "cdrom.h"
    "cdrom.cpp"
    "cli.h"
    "color.h"
    "cpu.h"
    "cpu.cpp"
    "dma.h"
    "dma.cpp"
    "debug_server.h"
    "debug_server.cpp"
    "debug_state.h"
    "debug_state.cpp"
    "debug_state_schema.inc"
    "rsp.h"
    "rsp.cpp"
    "disc.h"
    "disc.cpp"
    "gpu.h"
    "gpu.cpp"
    "mdec.h"
    "mdec.cpp"
    "gte.h"
    "gte.cpp"
    "interrupts.h"
    "interrupts.cpp"
    "machine.h"
    "machine.cpp"
    "mips_disasm.h"
    "mips_disasm.cpp"
    "memory_card.h"
    "memory_card.cpp"
    "pad.h"
    "pch.h"
    "raster.h"
    "raster.cpp"
    "region.h"
    "region.cpp"
    "runner.h"
    "runner.cpp"
    "sio0.h"
    "sio0.cpp"
    "sio1.h"
    "sio1.cpp"
    "spu.h"
    "spu.cpp"
    "stb_image_write_impl.cpp"
    "timers.h"
    "timers.cpp"
    "test_harness.h"
    "test_harness.cpp"
    "str_format.h"
    "trace_dev.h"
    "trace_dev.cpp"
    "tty.h"
    "tty.cpp"
    ${PSX2_PLATFORM_SOURCE}
)

target_compile_features(psx2_base PUBLIC cxx_std_23)
target_include_directories(psx2_base PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(psx2_base PRIVATE "${CMAKE_SOURCE_DIR}/externals/stb")
if(MSVC)
    target_compile_definitions(psx2_base PUBLIC _CRT_SECURE_NO_WARNINGS)
endif()
if(WIN32)
    target_link_libraries(psx2_base PUBLIC ws2_32)
endif()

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
    # Link-time optimization for the emulator and its tests only. Third-party
    # dependencies are deliberately left out: building SDL with /GL adds minutes
    # to a clean build for no measurable gain in the emulator's hot paths.
    set_property(TARGET ${target} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
    set_property(TARGET ${target} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELWITHDEBINFO TRUE)
endfunction()

psx2_set_compile_options(psx2_base)

# Standard-library precompiled header. pch.h is intentionally free of project
# and platform headers so editing a device header does not rebuild every TU.
target_precompile_headers(psx2_base PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/pch.h")

# Developer check, not part of the default build: regenerate the debug state
# schema into a temporary file and compare it with the committed output.
find_program(PSX_DEBUG_PYTHON NAMES python python3)
find_program(PSX_DEBUG_CLANGXX NAMES clang++)
if(PSX_DEBUG_PYTHON AND PSX_DEBUG_CLANGXX)
    add_custom_target(psx2_debug_state_check
        COMMAND "${PSX_DEBUG_PYTHON}" "${CMAKE_SOURCE_DIR}/tools/gen_debug_state.py"
                --check --clang "${PSX_DEBUG_CLANGXX}"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Checking generated debug state schema"
    )
endif()

add_executable(psx2
    "main.cpp"
    "frontend_sdl.h"
    "frontend_sdl.cpp"
)

target_link_libraries(psx2 PRIVATE psx2_base SDL3::SDL3)
psx2_set_compile_options(psx2)

add_executable(psx2_dbg
    "debug_client.cpp"
)
target_link_libraries(psx2_dbg PRIVATE psx2_base)
psx2_set_compile_options(psx2_dbg)

if(BUILD_TESTING)
    add_executable(psx2_test
        "test_base.cpp"
    )

    target_link_libraries(psx2_test PRIVATE psx2_base)
    psx2_set_compile_options(psx2_test)

    add_test(NAME psx2_base COMMAND psx2_test)
    add_test(NAME psx2_cli_budget_trailing COMMAND psx2_test_cpu --budget 1000x)
    add_test(NAME psx2_cli_budget_negative COMMAND psx2_test_cpu --budget -1)
    add_test(NAME psx2_cli_manifest_missing COMMAND psx2_test_cpu --manifest)
    add_test(NAME psx2_cli_unknown COMMAND psx2_test_cpu --bogus)
    add_test(NAME psx2_cli_scale_range COMMAND psx2 --scale 9)
    add_test(NAME psx2_cli_help COMMAND psx2 --help)
    set_tests_properties(psx2_cli_budget_trailing psx2_cli_budget_negative
                         psx2_cli_manifest_missing psx2_cli_unknown psx2_cli_scale_range
                         PROPERTIES WILL_FAIL TRUE)
endif()

add_executable(psx2_test_cpu
    "cpu_test_runner.cpp"
)

target_link_libraries(psx2_test_cpu PRIVATE psx2_base)
psx2_set_compile_options(psx2_test_cpu)

add_executable(psx2_test_peterlemon
    "peterlemon_runner.cpp"
)

target_link_libraries(psx2_test_peterlemon PRIVATE psx2_base)
psx2_set_compile_options(psx2_test_peterlemon)

add_executable(psx2_bench
    "benchmark.cpp"
)

target_link_libraries(psx2_bench PRIVATE psx2_base)
psx2_set_compile_options(psx2_bench)

add_executable(psx2_test_gpu
    "gpu_test_runner.cpp"
)

target_link_libraries(psx2_test_gpu PRIVATE psx2_base)
target_include_directories(psx2_test_gpu SYSTEM PRIVATE "${CMAKE_SOURCE_DIR}/externals/stb")
psx2_set_compile_options(psx2_test_gpu)

add_executable(psx2_test_spu
    "spu_test_runner.cpp"
)

target_link_libraries(psx2_test_spu PRIVATE psx2_base)
psx2_set_compile_options(psx2_test_spu)

if(BUILD_TESTING)
    add_test(NAME psx2_test_cpu_help COMMAND psx2_test_cpu --help)
    if(EXISTS "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN" AND
       EXISTS "${CMAKE_SOURCE_DIR}/roms/tests/bin/cpu/cop.exe" AND
       EXISTS "${CMAKE_SOURCE_DIR}/roms/tests/JaCzekanski-ps1-tests/gte/test-all/test-all.exe")
        add_test(NAME psx2_jaczekanski_cpu COMMAND psx2_test_cpu
            --bios "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN"
            --manifest "${CMAKE_SOURCE_DIR}/roms/tests/cpu_tests.txt")
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/roms/tests/peterlemon_cpu_tests.txt")
        add_test(NAME psx2_peterlemon_cpu COMMAND psx2_test_peterlemon
            --manifest "${CMAKE_SOURCE_DIR}/roms/tests/peterlemon_cpu_tests.txt")
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/roms/tests/gpu_tests.txt")
        add_test(NAME psx2_gpu COMMAND psx2_test_gpu
            --manifest "${CMAKE_SOURCE_DIR}/roms/tests/gpu_tests.txt")
    endif()
    # BIOS-dependent conformance ROMs boot the kernel before the PS-EXE starts.
    if(EXISTS "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN" AND
       EXISTS "${CMAKE_SOURCE_DIR}/roms/tests/amidog/psxtest_cpu/psxtest_cpu.exe" AND
       EXISTS "${CMAKE_SOURCE_DIR}/roms/tests/amidog_cpu_tests.txt")
        add_test(NAME psx2_amidog_cpu COMMAND psx2_test_cpu
            --bios "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN"
            --manifest "${CMAKE_SOURCE_DIR}/roms/tests/amidog_cpu_tests.txt"
            --budget 200000000)
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN" AND
       EXISTS "${CMAKE_SOURCE_DIR}/roms/tests/spu_tests.txt")
        add_test(NAME psx2_spu_registers COMMAND psx2_test_cpu
            --bios "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN"
            --manifest "${CMAKE_SOURCE_DIR}/roms/tests/spu_tests.txt"
            --budget 200000000)
    endif()
    if(EXISTS "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN" AND
       EXISTS "${CMAKE_SOURCE_DIR}/roms/tests/spu_audio_tests.txt")
        add_test(NAME psx2_spu_audio COMMAND psx2_test_spu
            --bios "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN"
            --manifest "${CMAKE_SOURCE_DIR}/roms/tests/spu_audio_tests.txt"
            --budget 400000000)
        add_test(NAME psx2_spu_host_clock COMMAND psx2_test_spu
            --bios "${CMAKE_SOURCE_DIR}/roms/SCPH1001.BIN"
            --manifest "${CMAKE_SOURCE_DIR}/roms/tests/spu_audio_tests.txt"
            --budget 400000000
            --host-clock)
    endif()
    add_test(NAME psx2_test_spu_help COMMAND psx2_test_spu --help)
endif()

# Every v2 target shares psx2_set_compile_options, so the psx2_base PCH
# artifact is reusable. If a future target adds a definition, give it its own
# PCH instead of reusing this one.
foreach(psx2_target
        psx2
        psx2_dbg
        psx2_test
        psx2_test_cpu
        psx2_test_peterlemon
        psx2_bench
        psx2_test_gpu
        psx2_test_spu)
    if(TARGET ${psx2_target})
        target_precompile_headers(${psx2_target} REUSE_FROM psx2_base)
    endif()
endforeach()
