#include "base.h"
#include "frontend_sdl.h"
#include "machine.h"
#include "str_format.h"
#include "test_harness.h"
#include "tty.h"

#include <cstdio>
#include <cstdlib>
#include <print>
#include <string_view>

struct Options {
    Str bios;
    Str exe;
    Str cd;
    u32 scale = 0; // 0 = largest whole multiple that fits the desktop
    bool headless = false;
    bool no_audio = false;
    bool audio_stats = false;
    bool precise = false;
    bool no_cache = false;
    bool paranoid = false;
    bool trace_cd = false;
    bool bilinear_filter = true;
    Str trace_gpu;
    Str tag_dump;
    u32 trace_field = 0;
};

static Str prompt_bios_path(char* buffer, iz capacity) {
    std::print("BIOS path: ");
    std::fflush(stdout);
    if (!std::fgets(buffer, (int)capacity, stdin)) {
        return {};
    }
    return str_trim(str_from_cstr(buffer));
}

static void flush_tty(Tty* tty) {
    if (tty->len == 0) {
        return;
    }
    for (iz i = 0; i < tty->len; i++) {
        std::fputc(tty->data[i], stdout);
    }
    std::fflush(stdout);
    tty->len = 0;
}

static bool parse_scale(char const* text, u32* out) {
    char* end = nullptr;
    long value = std::strtol(text, &end, 10);
    if (!end || *end != '\0' || value < 0 || value > 8) {
        return false;
    }
    *out = (u32)value;
    return true;
}

// Returns 1 when help was printed, -1 on error, and 0 to continue.
static int parse_args(int argc, char** argv, Options* options) {
    for (int i = 1; i < argc; i++) {
        std::string_view arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            std::println("Usage: {} [--headless] [--no-audio] [--audio-stats] [--precise] [--no-cache] [--scale N] [--trace-cd] "
                         "[--filter nearest|bilinear] "
                         "[--trace-gpu PATH] [--tag-dump PATH] [--trace-field N] "
                         "[--cd PATH] [--exe PATH] [BIOS path]",
                         argv[0]);
            std::println("  --headless     run without a window");
            std::println("  --no-audio     run without opening an audio device");
            std::println("  --audio-stats  print host audio queue health when the window closes");
            std::println("  --precise      single-step instead of the scheduled block path");
            std::println("  --no-cache     scheduled path without the block cache");
            std::println("  --paranoid     verify cached block words on every entry");
            std::println("  --scale N      window scale: 0 = largest whole multiple that fits, "
                         "1-8 explicit (default 0)");
            std::println("  --filter MODE  texture filtering: bilinear (default) or nearest");
            std::println("  --cd PATH      mount a disc image (.cue, .bin, or .iso)");
            std::println("  --trace-cd     log CD-ROM commands, responses, and sectors");
            std::println("  --trace-gpu PATH  log GP0 commands and tag written pixels");
            std::println("  --tag-dump PATH   dump the pixel tags and VRAM of one field");
            std::println("  --trace-field N   field to dump (default 0)");
            std::println("  --exe PATH     load a PS-EXE instead of the shell (boots the BIOS "
                         "first when a BIOS path is given)");
            return 1;
        }
        if (arg == "--headless") {
            options->headless = true;
        } else if (arg == "--no-audio") {
            options->no_audio = true;
        } else if (arg == "--audio-stats") {
            options->audio_stats = true;
        } else if (arg == "--precise") {
            options->precise = true;
        } else if (arg == "--no-cache") {
            options->no_cache = true;
        } else if (arg == "--paranoid") {
            options->paranoid = true;
        } else if (arg == "--trace-cd") {
            options->trace_cd = true;
        } else if (arg == "--filter") {
            if (i + 1 >= argc) {
                std::println(stderr, "--filter requires a mode (nearest or bilinear)");
                return -1;
            }
            std::string_view mode = argv[++i];
            if (mode == "bilinear") {
                options->bilinear_filter = true;
            } else if (mode == "nearest") {
                options->bilinear_filter = false;
            } else {
                std::println(stderr, "invalid --filter mode, expected nearest or bilinear");
                return -1;
            }
        } else if (arg == "--trace-gpu") {
            if (i + 1 >= argc) {
                std::println(stderr, "--trace-gpu requires a path");
                return -1;
            }
            options->trace_gpu = str_from_cstr(argv[++i]);
        } else if (arg == "--tag-dump") {
            if (i + 1 >= argc) {
                std::println(stderr, "--tag-dump requires a path");
                return -1;
            }
            options->tag_dump = str_from_cstr(argv[++i]);
        } else if (arg == "--trace-field") {
            char* end = nullptr;
            unsigned long value = i + 1 < argc ? std::strtoul(argv[++i], &end, 10) : 0;
            if (i >= argc || !end || *end != '\0' || value > 0xFFFF) {
                std::println(stderr, "invalid --trace-field value, expected a field number");
                return -1;
            }
            options->trace_field = (u32)value;
        } else if (arg == "--scale") {
            if (i + 1 >= argc || !parse_scale(argv[++i], &options->scale)) {
                std::println(stderr, "invalid --scale value, expected 0-8");
                return -1;
            }
        } else if (arg == "--exe") {
            if (i + 1 >= argc) {
                std::println(stderr, "--exe requires a path");
                return -1;
            }
            options->exe = str_from_cstr(argv[++i]);
        } else if (arg == "--cd") {
            if (i + 1 >= argc) {
                std::println(stderr, "--cd requires a path");
                return -1;
            }
            options->cd = str_from_cstr(argv[++i]);
        } else if (arg.starts_with("--")) {
            std::println(stderr, "unknown option: {}", arg);
            return -1;
        } else if (options->bios.len == 0) {
            options->bios = str_from_cstr(argv[i]);
        } else {
            std::println(stderr, "unexpected argument: {}", arg);
            return -1;
        }
    }
    return 0;
}

struct Sideload {
    Str exe_data;
    bool pending = false;
};

enum class SideloadStep {
    Continue,
    Failed,
};

static bool read_exe(Arena* persistent, Str path, Str* exe_data) {
    if (!file_read(persistent, path, exe_data)) {
        std::println(stderr, "could not read EXE: {}", path);
        return false;
    }
    return true;
}

// Loads the PS-EXE once the BIOS has booted far enough to provide a kernel.
static bool apply_sideload(Machine* machine, Str exe_data) {
    PsxExe exe{};
    if (!psx_exe_load(machine, exe_data, &exe)) {
        std::println(stderr, "invalid PS-EXE");
        return false;
    }
    std::println("sideloaded EXE at entry {:08x}", exe.entry);
    std::fflush(stdout);
    return true;
}

// Advances the boot-to-sideload handoff by the cycles the last run consumed.
// The BIOS boot lands on the shared sideload hook, where the PS-EXE replaces
// the shell.
static SideloadStep sideload_step(Machine* machine, Sideload* sideload, u64 cycles,
                                  u64* boot_budget) {
    if (!sideload->pending) {
        return SideloadStep::Continue;
    }
    if (harness_at_sideload_hook(machine->cpu.pc)) {
        sideload->pending = false;
        return apply_sideload(machine, sideload->exe_data) ? SideloadStep::Continue
                                                           : SideloadStep::Failed;
    }
    if (*boot_budget <= cycles) {
        *boot_budget = 0;
        std::println(stderr, "BIOS did not reach the sideload hook");
        return SideloadStep::Failed;
    }
    *boot_budget -= cycles;
    return SideloadStep::Continue;
}

// The scheduled run stops before an observation PC. After the poller has seen
// it, acknowledge it so the next run executes that instruction without
// resetting the device cursors.
static void ack_watch(Machine* machine, Sideload const* sideload) {
    if (!machine_watch_contains(machine, machine->cpu.pc)) {
        return;
    }
    bool at_hook = harness_at_sideload_hook(machine->cpu.pc);
    if (at_hook && sideload->pending) {
        return;
    }
    machine_ack_watch(machine);
}

struct HostInput {
    Frontend* frontend = nullptr;
    SpuAudioSink sink{};
};

// One-shot dump of the pixel writer tags and VRAM for the requested field.
struct TagDump {
    Str path;
    u32 field = 0;
    bool done = false;
};

static void maybe_dump_tags(Machine* machine, TagDump* dump) {
    if (dump->path.len == 0 || dump->done || !machine->gpu.tag_ready) {
        return;
    }
    dump->done = true;

    Arena* scratch = arena_create(8 << 20);
    Str tags_path = str_concat(scratch, dump->path, str_from_cstr(".tags"));
    Str vram_path = str_concat(scratch, dump->path, str_from_cstr(".vram"));
    char* tags_c = str_to_cstr(scratch, tags_path);
    char* vram_c = str_to_cstr(scratch, vram_path);

    bool ok = true;
    if (FILE* f = std::fopen(tags_c, "wb")) {
        std::fwrite(machine->gpu.tag_snapshot, sizeof(u16), GPU_VRAM_PIXELS, f);
        std::fclose(f);
    } else {
        ok = false;
    }
    if (FILE* f = std::fopen(vram_c, "wb")) {
        std::fwrite(machine->gpu.vram, sizeof(u16), GPU_VRAM_PIXELS, f);
        std::fclose(f);
    } else {
        ok = false;
    }

    GpuDisplayArea area = gpu_display_area(&machine->gpu);
    std::println("trace: field {} tags {} vram {} display {},{} {}x{}", machine->gpu.field_index,
                 ok ? "written" : "failed", ok ? "written" : "failed", area.x, area.y, area.width,
                 area.height);
    std::fflush(stdout);
    arena_destroy(scratch);
}

// Supplied to the machine at construction. Before the window exists the BIOS is
// already probing the ports, so report an idle controller. The worker reads the
// snapshot the main thread publishes; it never touches SDL input state.
static u16 host_pad_buttons(void* ctx) {
    HostInput* input = (HostInput*)ctx;
    if (!input || !input->frontend) {
        return PAD_BUTTONS_RELEASED;
    }
    return frontend_pad_state(input->frontend);
}

// Everything the worker needs to boot, emulate, and produce audio. The main
// thread only reads `ok` after the join.
struct WindowWorker {
    Machine* machine;
    Frontend* frontend;
    Sideload* sideload;
    TagDump* tag_dump;
    Tty tty{};
    u64 boot_budget = HARNESS_DEFAULT_BUDGET;
    bool precise = false;
    bool ok = true;
};

static int window_worker(void* data) {
    WindowWorker* worker = (WindowWorker*)data;
    Machine* machine = worker->machine;
    Frontend* frontend = worker->frontend;

    while (frontend_running(frontend)) {
        if (machine->spu_clock == SpuClock::Host) {
            u32 wanted = frontend_audio_wanted(frontend);
            if (wanted > 0) {
                machine_audio_sync(machine, wanted);
            }
        }

        u64 frame_start = frontend_now_ns();
        do {
            u64 cycles = worker->precise ? machine_step(machine)
                                         : machine_run(machine, 4'000'000, true);
            tty_poll_bios(&worker->tty, &machine->cpu);
            if (sideload_step(machine, worker->sideload, cycles, &worker->boot_budget) ==
                SideloadStep::Failed) {
                worker->ok = false;
                frontend_fail(frontend);
                return 1;
            }
            if (!worker->precise) {
                ack_watch(machine, worker->sideload);
            }
        } while (!machine->gpu.frame_ready);

        machine->gpu.frame_ready = false;
        flush_tty(&worker->tty);
        maybe_dump_tags(machine, worker->tag_dump);
        frontend_capture(frontend);
        frontend_pace(frame_start + gpu_field_duration_ns(&machine->gpu));
    }
    return 0;
}

static int run(Machine* machine, bool headless, bool no_audio, bool audio_stats, bool precise,
               u32 scale, Arena* persistent, Sideload sideload, HostInput* host_input,
               TagDump* tag_dump) {
    Tty tty{};
    u64 boot_budget = HARNESS_DEFAULT_BUDGET;

    if (headless) {
        // The scheduled run stops at the BIOS TTY call sites, so the poller
        // sees every write without single-stepping the whole boot.
        for (;;) {
            u64 cycles = precise ? machine_step(machine) : machine_run(machine, 4'000'000, false);
            tty_poll_bios(&tty, &machine->cpu);
            flush_tty(&tty);
            if (machine->gpu.frame_ready) {
                machine->gpu.frame_ready = false;
                maybe_dump_tags(machine, tag_dump);
            }
            if (sideload_step(machine, &sideload, cycles, &boot_budget) ==
                SideloadStep::Failed) {
                return 1;
            }
            if (!precise) {
                ack_watch(machine, &sideload);
            }
        }
    }

    Frontend* frontend =
        frontend_create(persistent, &machine->gpu, scale, no_audio ? nullptr : &host_input->sink);
    if (!frontend) {
        return 1;
    }
    host_input->frontend = frontend;
    frontend_audio_stats_enable(frontend, audio_stats);
    u64 emulation_start = frontend_now_ns();

    // With a playback device the SPU follows the device's queue instead of the
    // field loop. Headless and --no-audio runs keep the deterministic clock.
    machine_set_spu_clock(machine, host_input->sink.queued ? SpuClock::Host : SpuClock::Cycle);

    WindowWorker worker{};
    worker.machine = machine;
    worker.frontend = frontend;
    worker.sideload = &sideload;
    worker.tag_dump = tag_dump;
    worker.boot_budget = boot_budget;
    worker.precise = precise;

    if (!frontend_start_worker(frontend, window_worker, &worker)) {
        std::println(stderr, "could not start the emulation worker");
        frontend_destroy(frontend);
        host_input->frontend = nullptr;
        return 1;
    }

    // The main thread only pumps events and presents the newest frame. A native
    // move loop blocks here, while the worker keeps emulating and filling the
    // audio queue.
    while (frontend_wait(frontend)) {
        if (frontend_failed(frontend)) {
            break;
        }
        frontend_present(frontend);
    }

    frontend_stop_worker(frontend);
    u64 emulation_end = frontend_now_ns();
    frontend_destroy(frontend);
    if (audio_stats) {
        f64 wall = (f64)(emulation_end - emulation_start) / 1'000'000'000.0;
        f64 emulated = (f64)machine->cpu.cycles_total / (f64)GPU_CPU_CLOCK_HZ;
        std::println("emulation: wall={:.2f}s emulated={:.2f}s cpu_rate={:.2f}x clock={}", wall,
                     emulated, wall > 0.0 ? emulated / wall : 0.0,
                     machine->spu_clock == SpuClock::Host ? "host" : "cycle");
    }
    host_input->frontend = nullptr;
    return worker.ok ? 0 : 1;
}

static bool load_bios(Arena* persistent, Str path, Str* bios_data) {
    if (!file_read(persistent, path, bios_data)) {
        std::println(stderr, "could not read BIOS: {}", path);
        return false;
    }
    if (bios_data->len != (iz)BUS_BIOS_SIZE) {
        std::println(stderr, "invalid BIOS size: expected {}, got {}", (iz)BUS_BIOS_SIZE,
                     bios_data->len);
        return false;
    }
    return true;
}

int main(int argc, char** argv) {
    Options options;
    int parsed = parse_args(argc, argv, &options);
    if (parsed > 0) {
        return 0;
    }
    if (parsed < 0) {
        return 1;
    }

    char bios_buffer[1024] = {};
    if (options.bios.len == 0 && options.exe.len == 0) {
        options.bios = prompt_bios_path(bios_buffer, (iz)sizeof(bios_buffer));
        if (options.bios.len == 0) {
            std::println(stderr, "no BIOS path provided");
            return 1;
        }
    }

    Arena* persistent = arena_create(64 << 20);

    Str bios_data;
    if (options.bios.len > 0 && !load_bios(persistent, options.bios, &bios_data)) {
        return 1;
    }

    HostInput host_input{};

    Disc disc{};
    if (options.cd.len > 0) {
        Str error;
        if (!disc_load(&disc, options.cd, DiscRegion::America, &error)) {
            std::println(stderr, "could not load disc {}: {}", options.cd, error);
            return 1;
        }
        std::println("mounted disc: {}", options.cd);
    }

    MachineConfig config{};
    config.bios = bios_data.data;
    config.bios_len = bios_data.len;
    config.pad_input = host_pad_buttons;
    config.pad_input_ctx = &host_input;
    config.disc = disc.present ? &disc : nullptr;
    config.audio_sink = &host_input.sink;
    config.trace_cd = options.trace_cd;
    Machine* machine = machine_create(persistent, config);
    machine->gpu.filter_bilinear = options.bilinear_filter;
    machine->cache.enabled = !options.no_cache;
    machine->cache.paranoid = options.paranoid;

    TagDump tag_dump{};
    tag_dump.path = options.tag_dump;
    tag_dump.field = options.trace_field;

    if (options.trace_gpu.len > 0) {
        char* path = str_to_cstr(persistent, options.trace_gpu);
        machine->gpu.trace_file = std::fopen(path, "w");
        if (!machine->gpu.trace_file) {
            std::println(stderr, "could not open GPU trace: {}", options.trace_gpu);
            return 1;
        }
        // One tag per VRAM pixel, owned by the machine's persistent arena.
        machine->gpu.pixel_tags = push_array(persistent, u16, GPU_VRAM_PIXELS);
        machine->gpu.tag_snapshot = push_array(persistent, u16, GPU_VRAM_PIXELS);
        machine->gpu.trace_field = options.trace_field;
        std::println("GPU trace: {} (field {})", options.trace_gpu, options.trace_field);
    }

    Sideload sideload{};
    if (options.exe.len > 0) {
        if (!read_exe(persistent, options.exe, &sideload.exe_data)) {
            return 1;
        }
        // A supplied BIOS boots first so the program starts with a kernel; the
        // EXE is loaded when the boot reaches the sideload hook.
        sideload.pending = bios_data.len > 0;
        if (sideload.pending) {
            std::println("EXE {} sideloads after BIOS boot", options.exe);
        } else {
            if (!apply_sideload(machine, sideload.exe_data)) {
                return 1;
            }
        }
    } else if (disc.present) {
        // No host EXE: take the executable named by the disc's SYSTEM.CNF at the
        // same hook. The BIOS still runs, so the SCE logo and kernel are real.
        Str boot_data;
        Str boot_name;
        Str boot_error;
        if (!disc_boot_exe(&disc, persistent, &boot_data, &boot_name, &boot_error)) {
            std::println(stderr, "disc boot: {}",
                         std::string_view((char const*)boot_error.data, (size_t)boot_error.len));
            return 1;
        }
        sideload.exe_data = boot_data;
        std::println("disc boot: {}",
                     std::string_view((char const*)boot_name.data, (size_t)boot_name.len));
        sideload.pending = bios_data.len > 0;
        if (sideload.pending) {
            std::println("disc boots after BIOS");
        } else if (!apply_sideload(machine, sideload.exe_data)) {
            return 1;
        }
    } else {
        std::println("loaded BIOS: {}", options.bios);
    }

    int result =
        run(machine, options.headless, options.no_audio, options.audio_stats, options.precise,
            options.scale, persistent, sideload, &host_input, &tag_dump);

    if (machine->gpu.trace_file) {
        std::fclose(machine->gpu.trace_file);
        machine->gpu.trace_file = nullptr;
    }

    disc_unload(&disc);
    arena_destroy(persistent);
    return result;
}
