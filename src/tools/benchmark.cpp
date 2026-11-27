#include "base.h"
#include "fastmem_mode.h"
#include "jit_mode.h"
#include "machine.h"
#include "parse.h"
#include "sideload.h"
#include "str_format.h"

#if PSX_ENABLE_JIT
#include "jit.h"
#endif

#include <cstdlib>
#include <print>
#include <string_view>

// A fixed headless workload for `platform/build-config`: load a self-contained
// PS-EXE, run a cycle budget, and report throughput. `both` runs the precise
// single-step path and the scheduled block path; `jit` adds the compiled
// backend; `all` runs precise, scheduled, and JIT on fresh machines.
enum class BenchPath {
    Precise,
    Scheduled,
    Both,
    ScheduledNoCache,
    Jit,
    All,
};

struct Options {
    Str rom = str_from_cstr("roms/tests/PeterLemon-PSX/CPUTest/CPU/ADDU/CPUADDU.exe");
    u64 cycles = 8'000'000;
    BenchPath path = BenchPath::Precise;
    JitMode jit = JitMode::Auto;
    FastmemMode fastmem = FastmemMode::Auto;
    bool profile = false;
};

static void usage(char const* program) {
    std::println("Usage: {} [--rom PATH] [--cycles N] "
                 "[--path precise|scheduled|both|nocache|jit|all] "
                 "[--jit off|on|auto] [--fastmem off|on|auto] [--profile]",
                 program);
    std::println("  --rom PATH   self-contained PS-EXE workload");
    std::println("  --cycles N   emulated-cycle budget (default {})", 8'000'000);
    std::println("  --path MODE  precise, scheduled, both, nocache, jit, or all (default precise)");
    std::println("  --jit MODE   host code generation for the jit path: off, on, or auto");
    std::println("  --fastmem MODE  guest memory window: off, on, or auto");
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
            } else if (mode == "jit") {
                options->path = BenchPath::Jit;
            } else if (mode == "all") {
                options->path = BenchPath::All;
            } else {
                std::println(stderr,
                             "invalid --path mode, expected precise, scheduled, both, nocache, "
                             "jit, or all");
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
        } else if (arg == "--fastmem") {
            if (i + 1 >= argc) {
                std::println(stderr, "--fastmem requires a mode (off, on, or auto)");
                return false;
            }
            std::string_view mode = argv[++i];
            if (mode == "off") {
                options->fastmem = FastmemMode::Off;
            } else if (mode == "on") {
                options->fastmem = FastmemMode::On;
            } else if (mode == "auto") {
                options->fastmem = FastmemMode::Auto;
            } else {
                std::println(stderr, "invalid --fastmem mode, expected off, on, or auto");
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
    u64 compiles;
    u64 patches;
    MachineProfile profile;
};

static bool load_workload(Str rom, bool fastmem, Machine** out_machine, Arena** out_arena) {
    Arena* arena = arena_create(64 << 20);
    CHECK(arena);
    bool keep = false;
    DEFER({
        if (!keep)
            arena_destroy(arena);
    });

    MachineConfig config{};
    config.fastmem = fastmem;
    Machine* machine = machine_create(arena, config);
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

static bool run_precise(Str rom, u64 budget, bool profile, bool fastmem, RunResult* out) {
    Machine* machine = nullptr;
    Arena* arena = nullptr;
    if (!load_workload(rom, fastmem, &machine, &arena)) {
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

static bool run_scheduled(Str rom, u64 budget, bool use_cache, bool use_jit, JitMode jit_mode,
                          bool fastmem, RunResult* out) {
    Machine* machine = nullptr;
    Arena* arena = nullptr;
    if (!load_workload(rom, fastmem, &machine, &arena)) {
        return false;
    }
    DEFER({ arena_destroy(arena); });
    machine->cache.enabled = use_cache;

    if (use_jit && jit_mode == JitMode::Off) {
        std::println(stderr, "the jit path requires --jit on or auto");
        return false;
    }
    if (use_jit) {
#if PSX_ENABLE_JIT
        if (!jit_host_supported()) {
            std::println(stderr, "JIT is not available on this host");
            return false;
        }
        machine->cache.jit = jit_create(machine->persistent);
        if (machine->cache.jit == nullptr) {
            std::println(stderr, "could not create the JIT backend");
            return false;
        }
#else
        std::println(stderr, "this build has no JIT backend");
        return false;
#endif
    }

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
    out->compiles = 0;
    out->patches = 0;
#if PSX_ENABLE_JIT
    if (use_jit && machine->cache.jit != nullptr) {
        out->compiles = jit_compile_count(machine->cache.jit);
        out->patches = jit_patch_count(machine->cache.jit);
    }
#endif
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

    bool run_precise_path =
        options.path == BenchPath::Precise || options.path == BenchPath::Both ||
        options.path == BenchPath::All;
    bool run_scheduled_path =
        options.path == BenchPath::Scheduled || options.path == BenchPath::Both ||
        options.path == BenchPath::All;
    bool run_nocache_path = options.path == BenchPath::ScheduledNoCache;
    bool run_jit_path = options.path == BenchPath::Jit || options.path == BenchPath::All;

    if (run_jit_path && options.jit == JitMode::Off) {
        std::println(stderr, "--path jit requires --jit on or auto");
        return 1;
    }

    bool fastmem = options.fastmem != FastmemMode::Off;

    RunResult precise{};
    if (run_precise_path) {
        if (!run_precise(options.rom, options.cycles, options.profile, fastmem, &precise)) {
            return 1;
        }
    }

    RunResult scheduled{};
    if (run_scheduled_path) {
        if (!run_scheduled(options.rom, options.cycles, true, false, options.jit, fastmem,
                           &scheduled)) {
            return 1;
        }
    }

    RunResult jit{};
    if (run_jit_path) {
        if (!run_scheduled(options.rom, options.cycles, true, true, options.jit, fastmem, &jit)) {
            return 1;
        }
    }

    RunResult nocache{};
    if (run_nocache_path) {
        if (!run_scheduled(options.rom, options.cycles, false, false, options.jit, fastmem,
                           &nocache)) {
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
    if (run_jit_path) {
        std::println("jit:       {:.3f} s  {:.0f} cycles/s  ({} compiles, {} patches)",
                     jit.seconds, rate(jit), jit.compiles, jit.patches);
    }
    if (options.path == BenchPath::Both) {
        f64 ratio = rate(precise) > 0.0 ? rate(scheduled) / rate(precise) : 0.0;
        std::println("ratio:     {:.2f}x", ratio);
    }
    if (options.path == BenchPath::All) {
        f64 scheduled_vs_precise = rate(precise) > 0.0 ? rate(scheduled) / rate(precise) : 0.0;
        f64 jit_vs_precise = rate(precise) > 0.0 ? rate(jit) / rate(precise) : 0.0;
        f64 jit_vs_scheduled = rate(scheduled) > 0.0 ? rate(jit) / rate(scheduled) : 0.0;
        std::println("scheduled/precise: {:.2f}x", scheduled_vs_precise);
        std::println("jit/precise:       {:.2f}x", jit_vs_precise);
        std::println("jit/scheduled:     {:.2f}x", jit_vs_scheduled);
    }
    return 0;
}
