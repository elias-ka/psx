#include "gpu.h"
#include "machine.h"
#include "test_harness.h"

#include <cstdlib>
#include <print>
#include <string_view>
#include <vector>

struct PeterEntry {
    Str name;
    Str path;
};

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

static bool parse_manifest(Str data, std::vector<PeterEntry>* entries) {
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
        entries->push_back(entry);
    }
    return true;
}

int main(int argc, char** argv) {
    char const* manifest_path = "roms/tests/peterlemon_cpu_tests.txt";
    u32 budget = 2'000'000;
    std::vector<std::string> selected;

    for (int i = 1; i < argc; i++) {
        std::string_view arg = argv[i];
        if (arg == "--manifest" && i + 1 < argc) {
            manifest_path = argv[++i];
        } else if (arg == "--budget" && i + 1 < argc) {
            budget = (u32)std::strtoul(argv[++i], nullptr, 10);
        } else if (arg == "--help" || arg == "-h") {
            std::println("Usage: {} [--manifest <path>] [--budget <steps>] [test...]", argv[0]);
            return 0;
        } else if (arg.starts_with("--")) {
            std::println(stderr, "unknown option: {}", arg);
            return 1;
        } else {
            selected.emplace_back(arg);
        }
    }

    Arena* persistent = arena_create(64 << 20);
    Arena* scratch = arena_create(4 << 20);

    Str manifest_data;
    if (!file_read(persistent, str_from_cstr(manifest_path), &manifest_data)) {
        std::println(stderr, "could not read manifest: {}", manifest_path);
        return 1;
    }

    std::vector<PeterEntry> entries;
    if (!parse_manifest(manifest_data, &entries)) {
        std::println(stderr, "invalid manifest: {}", manifest_path);
        return 1;
    }
    if (entries.empty()) {
        std::println(stderr, "no tests in manifest: {}", manifest_path);
        return 1;
    }

    Str base = path_dir(str_from_cstr(manifest_path));
    Machine* machine = machine_create(persistent, scratch, nullptr, 0);

    iz ran = 0;
    iz passed = 0;
    iz failed = 0;

    for (PeterEntry const& entry : entries) {
        std::string_view name((char const*)entry.name.data, (size_t)entry.name.len);
        bool wanted = selected.empty();
        for (auto const& wanted_name : selected) {
            if (wanted_name == name) {
                wanted = true;
                break;
            }
        }
        if (!wanted) {
            continue;
        }

        ran++;
        machine_reset(machine);

        Str exe_path = str_join(persistent, base, entry.path);
        Str data;
        if (!file_read(persistent, exe_path, &data)) {
            std::println("[{}] FAIL (read)", name);
            failed++;
            continue;
        }

        PsxExe exe;
        if (!psx_exe_load(machine, data, &exe)) {
            std::println("[{}] FAIL (load)", name);
            failed++;
            continue;
        }

        for (u32 i = 0; i < budget; i++) {
            machine_step(machine);
        }

        GpuResult result = gpu_scan_peterlemon(&machine->gpu);
        if (result == GpuResult::Pass) {
            std::println("[{}] PASS", name);
            passed++;
        } else if (result == GpuResult::Fail) {
            std::println("[{}] FAIL", name);
            failed++;
        } else {
            std::println("[{}] UNKNOWN (no PASS/FAIL pixels)", name);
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
