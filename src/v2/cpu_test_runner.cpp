#include "test_harness.h"

#include <cstdlib>
#include <print>
#include <string_view>

static void print_str(Str s) {
    std::print("{}", std::string_view((char const*)s.data, (size_t)s.len));
}

static void usage(char const* program) {
    std::println("Usage: {} --bios <path> [--manifest <path>] [--budget <steps>] [test...]",
                 program);
}

static Str path_dir(Str path) {
    iz i = path.len;
    while (i > 0 && path.data[i - 1] != '/' && path.data[i - 1] != '\\') {
        i--;
    }
    if (i > 0) {
        i--;
    }
    return str_take_head(path, i);
}

int main(int argc, char** argv) {
    char const* bios_path = nullptr;
    char const* manifest_path = "roms/tests/cpu_tests.txt";
    u32 budget = HARNESS_DEFAULT_BUDGET;

    Str test_names[32];
    iz test_count = 0;

    for (int i = 1; i < argc; i++) {
        std::string_view arg = argv[i];
        if (arg == "--bios" && i + 1 < argc) {
            bios_path = argv[++i];
        } else if (arg == "--manifest" && i + 1 < argc) {
            manifest_path = argv[++i];
        } else if (arg == "--budget" && i + 1 < argc) {
            budget = (u32)std::strtoul(argv[++i], nullptr, 10);
        } else if (arg == "--help" || arg == "-h") {
            usage(argv[0]);
            return 0;
        } else if (arg.starts_with("--")) {
            std::println(stderr, "unknown option: {}", arg);
            usage(argv[0]);
            return 1;
        } else if (test_count < (iz)countof(test_names)) {
            test_names[test_count++] = str_from_cstr(argv[i]);
        }
    }

    if (!bios_path) {
        std::println(stderr, "missing --bios");
        usage(argv[0]);
        return 1;
    }

    Arena* persistent = arena_create(64 << 20);
    Arena* scratch = arena_create(4 << 20);

    Str bios_data;
    if (!file_read(persistent, str_from_cstr(bios_path), &bios_data)) {
        std::println(stderr, "could not read BIOS: {}", bios_path);
        return 1;
    }
    if (bios_data.len != (iz)BUS_BIOS_SIZE) {
        std::println(stderr, "invalid BIOS size: expected {}, got {}", (iz)BUS_BIOS_SIZE,
                     bios_data.len);
        return 1;
    }

    Machine* machine = machine_create(persistent, scratch, bios_data.data, bios_data.len);

    Str manifest_data;
    if (!file_read(persistent, str_from_cstr(manifest_path), &manifest_data)) {
        std::println(stderr, "could not read manifest: {}", manifest_path);
        return 1;
    }

    TestManifest manifest{};
    if (!manifest_load(&manifest, manifest_data)) {
        std::println(stderr, "invalid manifest: {}", manifest_path);
        return 1;
    }

    Str manifest_base = path_dir(str_from_cstr(manifest_path));

    TestHarness harness{};
    harness.arena = persistent;
    harness.machine = machine;
    harness.instruction_budget = budget;

    iz ran = 0;
    iz passed = 0;
    iz failed = 0;

    for (iz i = 0; i < manifest.count; i++) {
        TestEntry* entry = &manifest.entries[i];

        bool selected = test_count == 0;
        for (iz j = 0; j < test_count; j++) {
            if (entry->name == test_names[j]) {
                selected = true;
                break;
            }
        }
        if (!selected) {
            continue;
        }

        ran++;
        std::print("[");
        print_str(entry->name);
        std::print("] ");

        TestEntry resolved = *entry;
        resolved.exe_path = str_join(persistent, manifest_base, entry->exe_path);
        resolved.log_path = str_join(persistent, manifest_base, entry->log_path);

        if (!file_exists(resolved.exe_path)) {
            std::println("MISSING exe: {}", std::string_view((char const*)resolved.exe_path.data,
                                                             (size_t)resolved.exe_path.len));
            failed++;
            continue;
        }
        if (!file_exists(resolved.log_path)) {
            std::println("MISSING log: {}", std::string_view((char const*)resolved.log_path.data,
                                                             (size_t)resolved.log_path.len));
            failed++;
            continue;
        }

        TestResult result = harness_run_test(&harness, &resolved);
        if (result.passed) {
            std::println("PASS");
            passed++;
        } else {
            if (result.boot_error) {
                std::println("FAIL (BIOS did not reach hook)");
            } else if (result.load_error) {
                std::println("FAIL (load error)");
            } else if (result.timeout) {
                std::println("FAIL (timeout)");
            } else if (result.output_mismatch) {
                std::println("FAIL (TTY output mismatch)");
            } else {
                std::println("FAIL");
            }
            std::println(stderr, "  pc={:08x} cause={:08x} epc={:08x} tty_len={}", machine->cpu.pc,
                         machine->cpu.cop0[COP0_CAUSE], machine->cpu.cop0[COP0_EPC],
                         harness.tty.len);
            if (harness.tty.len > 0) {
                std::println(
                    stderr, "  tty: {}",
                    std::string_view((char const*)harness.tty.data, (size_t)harness.tty.len));
            }
            failed++;
        }
    }

    std::println("summary: {} ran, {} passed, {} failed", ran, passed, failed);

    arena_destroy(scratch);
    arena_destroy(persistent);

    if (ran == 0) {
        return 1;
    }
    return failed == 0 ? 0 : 1;
}
