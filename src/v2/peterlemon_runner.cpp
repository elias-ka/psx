#include "gpu.h"
#include "machine.h"
#include "str_format.h"
#include "test_harness.h"

#include <cstdlib>
#include <print>

inline constexpr iz PETER_MANIFEST_ENTRIES = 64;
inline constexpr iz PETER_SELECTED_ENTRIES = 32;

struct PeterEntry {
    Str name;
    Str path;
};

struct PeterManifest {
    PeterEntry entries[PETER_MANIFEST_ENTRIES];
    iz count;
};

static bool parse_manifest(Str data, PeterManifest* manifest) {
    manifest->count = 0;
    Str rest = data;
    while (rest.len > 0) {
        Cut line = str_cut(rest, '\n');
        rest = line.tail;

        Str text = str_trim(line.head);
        if (text.len == 0 || text.data[0] == '#') {
            continue;
        }

        Cut first = str_cut(text, '|');
        if (!first.ok) {
            return false;
        }

        PeterEntry entry{};
        entry.name = str_trim(first.head);
        entry.path = str_trim(first.tail);
        if (!entry.name.len || !entry.path.len) {
            return false;
        }
        if (manifest->count >= PETER_MANIFEST_ENTRIES) {
            return false;
        }
        manifest->entries[manifest->count++] = entry;
    }
    return true;
}

static bool run_entry(Str base, PeterEntry const& entry, Machine* machine, u32 budget) {
    machine_reset(machine);

    Str exe_path = str_join(machine->persistent, base, entry.path);
    Str data;
    if (!file_read(machine->persistent, exe_path, &data)) {
        std::println("[{}] FAIL (read)", entry.name);
        return false;
    }

    PsxExe exe;
    if (!psx_exe_load(machine, data, &exe)) {
        std::println("[{}] FAIL (load)", entry.name);
        return false;
    }

    u64 start = machine->cpu.cycles_total;
    while (machine->cpu.cycles_total - start < budget) {
        u64 remaining = budget - (machine->cpu.cycles_total - start);
        machine_run(machine, remaining, false);
        if (machine_watch_contains(machine, machine->cpu.pc)) {
            machine_ack_watch(machine);
        }
    }

    GpuResult result = gpu_scan_peterlemon(&machine->gpu);
    if (result == GpuResult::Pass) {
        std::println("[{}] PASS", entry.name);
        return true;
    }
    if (result == GpuResult::Fail) {
        std::println("[{}] FAIL", entry.name);
        return false;
    }
    std::println("[{}] UNKNOWN (no PASS/FAIL pixels)", entry.name);
    return false;
}

int main(int argc, char** argv) {
    char const* manifest_path = "roms/tests/peterlemon_cpu_tests.txt";
    u32 budget = 2'000'000;
    Str selected[PETER_SELECTED_ENTRIES];
    iz selected_count = 0;

    for (int i = 1; i < argc; i++) {
        std::string_view arg = argv[i];
        if (arg == "--manifest" && i + 1 < argc) {
            manifest_path = argv[++i];
        } else if (arg == "--budget" && i + 1 < argc) {
            budget = (u32)std::strtoul(argv[++i], nullptr, 10);
        } else if (arg == "--help" || arg == "-h") {
            std::println("Usage: {} [--manifest <path>] [--budget <cycles>] [test...]", argv[0]);
            return 0;
        } else if (arg.starts_with("--")) {
            std::println(stderr, "unknown option: {}", arg);
            return 1;
        } else if (selected_count < (iz)countof(selected)) {
            selected[selected_count++] = str_from_cstr(argv[i]);
        } else {
            std::println(stderr, "too many test names");
            return 1;
        }
    }

    Arena* persistent = arena_create(64 << 20);

    Str manifest_data;
    if (!file_read(persistent, str_from_cstr(manifest_path), &manifest_data)) {
        std::println(stderr, "could not read manifest: {}", manifest_path);
        return 1;
    }

    PeterManifest manifest{};
    if (!parse_manifest(manifest_data, &manifest)) {
        std::println(stderr, "invalid manifest: {}", manifest_path);
        return 1;
    }
    if (manifest.count == 0) {
        std::println(stderr, "no tests in manifest: {}", manifest_path);
        return 1;
    }

    Str base = path_dir(str_from_cstr(manifest_path));
    Machine* machine = machine_create(persistent, MachineConfig{});

    iz ran = 0;
    iz passed = 0;
    iz failed = 0;

    for (iz i = 0; i < manifest.count; i++) {
        PeterEntry const& entry = manifest.entries[i];
        bool wanted = selected_count == 0;
        for (iz j = 0; j < selected_count; j++) {
            if (entry.name == selected[j]) {
                wanted = true;
                break;
            }
        }
        if (!wanted) {
            continue;
        }

        ran++;
        if (run_entry(base, entry, machine, budget)) {
            passed++;
        } else {
            failed++;
        }
    }

    std::println("summary: {} ran, {} passed, {} failed", ran, passed, failed);

    arena_destroy(persistent);

    if (ran == 0) {
        return 1;
    }
    return failed == 0 ? 0 : 1;
}
