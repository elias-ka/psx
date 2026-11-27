#include "base.h"
#include "jit_mode.h"
#include "machine.h"
#include "parse.h"
#include "sideload.h"
#include "str_format.h"

#include <cstdlib>
#include <print>
#include <string_view>

// A fixed headless workload for `platform/build-config`: load a self-contained
// PS-EXE, run a cycle budget, and report throughput. `both` runs the precise
// single-step path and the scheduled block path on fresh machines and prints
// their ratio.
enum class BenchPath {
    Precise,
    Scheduled,
    Both,
    ScheduledNoCache,
};

struct Options {
    Str rom = str_from_cstr("roms/tests/PeterLemon-PSX/CPUTest/CPU/ADDU/CPUADDU.exe");
    u64 cycles = 8'000'000;
    BenchPath path = BenchPath::Precise;
    JitMode jit = JitMode::Auto;
    bool profile = false;
};

static void usage(char const* program) {
    std::println("Usage: {} [--rom PATH] [--cycles N] [--path precise|scheduled|both] "
                 "[--jit off|on|auto] [--profile]",
                 program);
    std::println("  --rom PATH   self-contained PS-EXE workload");
    std::println("  --cycles N   emulated-cycle budget (default {})", 8'000'000);
    std::println("  --path MODE  precise, scheduled, both, or nocache (default precise)");
    std::println("  --jit MODE   host code generation: off, on, or auto (default auto)");
    std::println("  --profile    report precise-path per-subsystem wall-time shares");
}

static bool parse_options(int argc, char** argv, Options* options) {
    for (int i = 1; i < argc; i++) {
        std::string_view arg = argv[i];
        if (arg == "--rom") {
            if (i + 1 >= argc) {
                std::println(stderr, "--rom requires a path");
                return false;
            }
            options->rom = str_from_cstr(argv[++i]);
        } else if (arg == "--cycles") {
            if (i + 1 >= argc || !parse_u64(str_from_cstr(argv[++i]), &options->cycles)) {
                std::println(stderr, "invalid --cycles value, expected a non-negative integer");
                return false;
            }
        } else if (arg == "--path") {
            if (i + 1 >= argc) {
                std::println(stderr, "--path requires a mode");
                return false;
            }
            std::string_view mode = argv[++i];
            if (mode == "precise") {
                options->path = BenchPath::Precise;
            } else if (mode == "scheduled") {
                options->path = BenchPath::Scheduled;
            } else if (mode == "both") {
                options->path = BenchPath::Both;
            } else if (mode == "nocache") {
                options->path = BenchPath::ScheduledNoCache;
            } else {
                std::println(stderr,
                             "invalid --path mode, expected precise, scheduled, both, or nocache");
                return false;
            }
        } else if (arg == "--profile") {
            options->profile = true;
        } else if (arg == "--jit") {
            if (i + 1 >= argc) {
                std::println(stderr, "--jit requires a mode (off, on, or auto)");
                return false;
            }
            std::string_view mode = argv[++i];
            if (mode == "off") {
                options->jit = JitMode::Off;
            } else if (mode == "on") {
                options->jit = JitMode::On;
            } else if (mode == "auto") {
                options->jit = JitMode::Auto;
            } else {
                std::println(stderr, "invalid --jit mode, expected off, on, or auto");
                return false;
            }
        } else if (arg == "--help" || arg == "-h") {
            usage(argv[0]);
            return false;
        } else {
            std::println(stderr, "unknown option: {}", arg);
            usage(argv[0]);
            return false;
        }
    }
    return true;
}

struct RunResult {
    u64 cycles;
    f64 seconds;
    MachineProfile profile;
};

static bool load_workload(Str rom, Machine** out_machine, Arena** out_arena) {
    Arena* arena = arena_create(64 << 20);
    CHECK(arena);
    bool keep = false;
    DEFER({
        if (!keep)
            arena_destroy(arena);
    });

    Machine* machine = machine_create(arena, MachineConfig{});
    Str data;
    if (!file_read(arena, rom, &data)) {
        std::println(stderr, "could not read ROM: {}", rom);
        return false;
    }

    PsxExe exe{};
    if (!psx_exe_load(machine, data, &exe)) {
        std::println(stderr, "invalid PS-EXE: {}", rom);
        return false;
    }

    *out_machine = machine;
    *out_arena = arena;
    keep = true;
    return true;
}

static bool run_precise(Str rom, u64 budget, bool profile, RunResult* out) {
    Machine* machine = nullptr;
    Arena* arena = nullptr;
    if (!load_workload(rom, &machine, &arena)) {
        return false;
    }
    DEFER({ arena_destroy(arena); });

    MachineProfile profile_data{};
    if (profile) {
        machine->profile = &profile_data;
    }

    u64 start_cycles = machine->cpu.cycles_total;
    u64 start_ns = machine_profile_now_ns();
    while (machine->cpu.cycles_total - start_cycles < budget) {
        machine_step(machine);
    }
    u64 end_ns = machine_profile_now_ns();

    out->cycles = machine->cpu.cycles_total - start_cycles;
    out->seconds = (f64)(end_ns - start_ns) / 1'000'000'000.0;
    out->profile = profile_data;
    return true;
}

static bool run_scheduled(Str rom, u64 budget, bool use_cache, RunResult* out) {
    Machine* machine = nullptr;
    Arena* arena = nullptr;
    if (!load_workload(rom, &machine, &arena)) {
        return false;
    }
    DEFER({ arena_destroy(arena); });
    machine->cache.enabled = use_cache;

    u64 start_cycles = machine->cpu.cycles_total;
    u64 start_ns = machine_profile_now_ns();
    while (machine->cpu.cycles_total - start_cycles < budget) {
        u64 remaining = budget - (machine->cpu.cycles_total - start_cycles);
        machine_run(machine, remaining, false);
        // Observation PCs stop the run before executing; acknowledge them so
        // the next run advances without resetting the device cursors.
        if (machine_watch_contains(machine, machine->cpu.pc)) {
            machine_ack_watch(machine);
        }
    }
    u64 end_ns = machine_profile_now_ns();

    out->cycles = machine->cpu.cycles_total - start_cycles;
    out->seconds = (f64)(end_ns - start_ns) / 1'000'000'000.0;
    out->profile = {};
    return true;
}

static void print_profile(MachineProfile const& profile, f64 seconds) {
    u64 total = profile.cpu_ns + profile.gpu_ns + profile.timer_ns + profile.device_ns;
    if (total == 0) {
        return;
    }
    std::println("profile ({} ns wall):", (u64)(seconds * 1'000'000'000.0));
    std::println("  cpu      {:5.1f}%  {} ms", 100.0 * (f64)profile.cpu_ns / (f64)total,
                 profile.cpu_ns / 1'000'000);
    std::println("  timers   {:5.1f}%  {} ms", 100.0 * (f64)profile.timer_ns / (f64)total,
                 profile.timer_ns / 1'000'000);
    std::println("  gpu      {:5.1f}%  {} ms", 100.0 * (f64)profile.gpu_ns / (f64)total,
                 profile.gpu_ns / 1'000'000);
    std::println("  devices  {:5.1f}%  {} ms", 100.0 * (f64)profile.device_ns / (f64)total,
                 profile.device_ns / 1'000'000);
}

static f64 rate(RunResult const& result) {
    return result.seconds > 0.0 ? (f64)result.cycles / result.seconds : 0.0;
}

int main(int argc, char** argv) {
    Options options;
    if (!parse_options(argc, argv, &options)) {
        return 1;
    }

    bool run_precise_path = options.path == BenchPath::Precise || options.path == BenchPath::Both;
    bool run_scheduled_path =
        options.path == BenchPath::Scheduled || options.path == BenchPath::Both;
    bool run_nocache_path = options.path == BenchPath::ScheduledNoCache;

    RunResult precise{};
    if (run_precise_path) {
        if (!run_precise(options.rom, options.cycles, options.profile, &precise)) {
            return 1;
        }
    }

    RunResult scheduled{};
    if (run_scheduled_path) {
        if (!run_scheduled(options.rom, options.cycles, true, &scheduled)) {
            return 1;
        }
    }

    RunResult nocache{};
    if (run_nocache_path) {
        if (!run_scheduled(options.rom, options.cycles, false, &nocache)) {
            return 1;
        }
    }

    std::println("benchmark: {}", options.rom);
    std::println("cycles:    {}", options.cycles);

    if (run_precise_path) {
        std::println("precise:   {:.3f} s  {:.0f} cycles/s", precise.seconds, rate(precise));
        if (options.profile) {
            print_profile(precise.profile, precise.seconds);
        }
    }
    if (run_nocache_path) {
        std::println("nocache:   {:.3f} s  {:.0f} cycles/s", nocache.seconds, rate(nocache));
    }
    if (run_scheduled_path) {
        std::println("scheduled: {:.3f} s  {:.0f} cycles/s", scheduled.seconds, rate(scheduled));
    }
    if (options.path == BenchPath::Both) {
        f64 ratio = rate(precise) > 0.0 ? rate(scheduled) / rate(precise) : 0.0;
        std::println("ratio:     {:.2f}x", ratio);
    }
    return 0;
}
