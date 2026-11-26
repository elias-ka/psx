#include "base.h"
#include "cli.h"
#include "debug_server.h"
#include "frontend_sdl.h"
#include "session.h"
#include "machine.h"
#include "str_format.h"
#include "sideload.h"

#include <cstdio>
#include <cstdlib>
#include <print>
#include <string_view>

struct Options {
    Str bios;
    Str exe;
    Str cd;
    Str card0;
    Str card1;
    ConsoleRegion region = ConsoleRegion::America;
    bool region_set = false;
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
    Str trace_dev;
    Str tag_dump;
    u32 trace_field = 0;
    Str debug_server;
    bool debug_json = false;
    bool debug_wait = false;
    bool break_at_entry = false;
};

static Str prompt_bios_path(char* buffer, iz capacity) {
    std::print("BIOS path: ");
    std::fflush(stdout);
    if (!std::fgets(buffer, (int)capacity, stdin)) {
        return {};
    }
    return str_trim(str_from_cstr(buffer));
}

static bool parse_scale(char const* text, u32* out) {
    return parse_u32_range(str_from_cstr(text), 0, 8, out);
}

// Returns 1 when help was printed, -1 on error, and 0 to continue.
static int parse_args(int argc, char** argv, Options* options) {
    for (int i = 1; i < argc; i++) {
        std::string_view arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            std::println("Usage: {} [--headless] [--no-audio] [--audio-stats] [--precise] [--no-cache] [--scale N] [--trace-cd] "
                         "[--filter nearest|bilinear] "
                         "[--trace-gpu PATH] [--tag-dump PATH] [--trace-field N] "
                         "[--trace-dev PATH] "
                         "[--debug-server [ADDR:]PORT] [--debug-json [ADDR:]PORT] "
                         "[--debug-wait] [--break-at-entry] "
                         "[--cd PATH] [--card0 PATH] [--card1 PATH] [--exe PATH] [--region MODE] [BIOS path]",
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
            std::println("  --card0 PATH   load/save a 128 KiB memory-card image in port 1");
            std::println("  --card1 PATH   load/save a 128 KiB memory-card image in port 2");
            std::println("  --region MODE  console region: auto, america, europe, or japan "
                         "(default auto)");
            std::println("  --trace-cd     log CD-ROM commands, responses, and sectors");
            std::println("  --trace-gpu PATH  log GP0 commands and tag written pixels");
            std::println("  --tag-dump PATH   dump the pixel tags and VRAM of one field");
            std::println("  --trace-dev PATH  log device register accesses and hot PCs for one field");
            std::println("  --trace-field N   field to dump (default 0)");
            std::println("  --debug-server [ADDR:]PORT  listen for a GDB/LLDB remote client");
            std::println("  --debug-json [ADDR:]PORT    listen for the psx_dbg agent client");
            std::println("  --debug-wait   hold the machine until the first debugger connects");
            std::println("  --break-at-entry  stop at the loaded PS-EXE/disc entry");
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
        } else if (arg == "--trace-dev") {
            if (i + 1 >= argc) {
                std::println(stderr, "--trace-dev requires a path");
                return -1;
            }
            options->trace_dev = str_from_cstr(argv[++i]);
        } else if (arg == "--debug-server") {
            if (i + 1 >= argc) {
                std::println(stderr, "--debug-server requires [ADDR:]PORT");
                return -1;
            }
            if (options->debug_server.len > 0) {
                std::println(stderr, "only one debug endpoint can be enabled per run");
                return -1;
            }
            options->debug_server = str_from_cstr(argv[++i]);
        } else if (arg == "--debug-json") {
            if (i + 1 >= argc) {
                std::println(stderr, "--debug-json requires [ADDR:]PORT");
                return -1;
            }
            if (options->debug_server.len > 0) {
                std::println(stderr, "only one debug endpoint can be enabled per run");
                return -1;
            }
            options->debug_server = str_from_cstr(argv[++i]);
            options->debug_json = true;
        } else if (arg == "--debug-wait") {
            options->debug_wait = true;
        } else if (arg == "--break-at-entry") {
            options->break_at_entry = true;
        } else if (arg == "--trace-field") {
            if (i + 1 >= argc ||
                !parse_u32_range(str_from_cstr(argv[++i]), 0, 0xFFFF, &options->trace_field)) {
                std::println(stderr, "invalid --trace-field value, expected a field number");
                return -1;
            }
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
        } else if (arg == "--card0" || arg == "--card1") {
            if (i + 1 >= argc) {
                std::println(stderr, "{} requires a path", arg);
                return -1;
            }
            if (arg == "--card0") {
                options->card0 = str_from_cstr(argv[++i]);
            } else {
                options->card1 = str_from_cstr(argv[++i]);
            }
        } else if (arg == "--region") {
            if (i + 1 >= argc) {
                std::println(stderr, "--region requires a mode (auto, america, europe, or japan)");
                return -1;
            }
            std::string_view mode = argv[++i];
            if (mode == "auto") {
                options->region_set = false;
            } else if (mode == "america") {
                options->region = ConsoleRegion::America;
                options->region_set = true;
            } else if (mode == "europe") {
                options->region = ConsoleRegion::Europe;
                options->region_set = true;
            } else if (mode == "japan") {
                options->region = ConsoleRegion::Japan;
                options->region_set = true;
            } else {
                std::println(stderr,
                             "invalid --region mode, expected auto, america, europe, or japan");
                return -1;
            }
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
    Str title;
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

struct HostInput {
    Frontend* frontend = nullptr;
    SpuAudioSink sink{};
};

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

static bool null_should_continue(void*) { return true; }

// The windowed host: the main thread owns the window, the worker runs the
// session against it.
struct WindowHost {
    Frontend* frontend = nullptr;
    SessionConfig* config = nullptr;
    SessionResult result{};
};

static bool window_should_continue(void* ctx) {
    WindowHost* host = (WindowHost*)ctx;
    return frontend_running(host->frontend);
}

static u64 window_now_ns(void*) { return frontend_now_ns(); }

static void window_pace(void*, u64 deadline_ns) { frontend_pace(deadline_ns); }

static u32 window_audio_wanted(void* ctx) {
    WindowHost* host = (WindowHost*)ctx;
    return frontend_audio_wanted(host->frontend);
}

static void window_after_field(void* ctx) {
    WindowHost* host = (WindowHost*)ctx;
    frontend_capture(host->frontend);
}

static int window_worker(void* data) {
    WindowHost* host = (WindowHost*)data;
    host->result = session_run(*host->config);
    if (!host->result.ok) {
        frontend_fail(host->frontend);
        return 1;
    }
    return 0;
}

static int run(Machine* machine, bool headless, bool no_audio, bool audio_stats, bool precise,
               u32 scale, Arena* persistent, Sideload sideload, HostInput* host_input,
               Str tag_dump_path, u32 tag_dump_field, DebugServer* debug, bool break_at_entry) {
    SessionConfig config{};
    config.machine = machine;
    config.debug = debug;
    config.exe_data = sideload.exe_data;
    config.sideload_pending = sideload.pending;
    config.precise = precise;
    config.break_at_entry = break_at_entry;
    config.tag_dump_path = tag_dump_path;
    config.tag_dump_field = tag_dump_field;

    if (headless) {
        config.host.should_continue = null_should_continue;
        config.host.flush_chunks = true;
        SessionResult result = session_run(config);
        return result.ok ? 0 : 1;
    }

    Frontend* frontend =
        frontend_create(persistent, &machine->gpu, scale, sideload.title,
                        no_audio ? nullptr : &host_input->sink);
    if (!frontend) {
        return 1;
    }
    host_input->frontend = frontend;
    frontend_audio_stats_enable(frontend, audio_stats);
    u64 emulation_start = frontend_now_ns();

    // With a playback device the SPU follows the device's queue instead of the
    // field loop. Headless and --no-audio runs keep the deterministic clock.
    machine_set_spu_clock(machine, host_input->sink.queued ? SpuClock::Host : SpuClock::Cycle);

    WindowHost host{};
    host.frontend = frontend;
    host.config = &config;
    config.host.ctx = &host;
    config.host.should_continue = window_should_continue;
    config.host.stop_on_frame = true;
    config.host.now_ns = window_now_ns;
    config.host.pace = window_pace;
    config.host.audio_wanted = window_audio_wanted;
    config.host.after_field = window_after_field;

    if (!frontend_start_worker(frontend, window_worker, &host)) {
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
        f64 field_ms = (f64)gpu_field_duration_ns(&machine->gpu) / 1'000'000.0;
        bool pal = (machine->gpu.status & (1u << 20)) != 0;
        std::println("emulation: wall={:.2f}s emulated={:.2f}s cpu_rate={:.2f}x clock={} "
                     "video={} field_ms={:.2f} frames={} fps={:.1f}",
                     wall, emulated, wall > 0.0 ? emulated / wall : 0.0,
                     machine->spu_clock == SpuClock::Host ? "host" : "cycle",
                     pal ? "PAL" : "NTSC", field_ms, host.result.fields,
                     wall > 0.0 ? (f64)host.result.fields / wall : 0.0);
    }
    host_input->frontend = nullptr;
    return host.result.ok ? 0 : 1;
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
    if (options.bios.len == 0 && options.exe.len == 0 && options.cd.len == 0) {
        options.bios = prompt_bios_path(bios_buffer, (iz)sizeof(bios_buffer));
        if (options.bios.len == 0) {
            std::println(stderr, "no BIOS path provided");
            return 1;
        }
    }

    Arena* persistent = arena_create(64 << 20);
    DEFER(arena_destroy(persistent));

    Str bios_data;
    if (options.bios.len > 0 && !load_bios(persistent, options.bios, &bios_data)) {
        return 1;
    }

    HostInput host_input{};

    // Read the host EXE first: its header marker can name the console region.
    Str exe_data;
    if (options.exe.len > 0 && !read_exe(persistent, options.exe, &exe_data)) {
        return 1;
    }

    Disc disc{};
    DEFER(disc_unload(&disc));
    // The BIOS names the console's region; it supplies the disc default so a
    // license-less image still reports the right one.
    ConsoleRegion bios_region = region_from_bios(bios_data, ConsoleRegion::America);
    if (options.cd.len > 0) {
        Str error;
        ConsoleRegion default_region = options.region_set ? options.region : bios_region;
        if (!disc_load(&disc, options.cd, default_region, &error)) {
            std::println(stderr, "could not load disc {}: {}", options.cd, error);
            return 1;
        }
        std::println("mounted disc: {}", options.cd);
    }

    // A disc without a BIOS has no shell to load it. Host PS-EXEs keep their
    // direct-load path, but a disc game needs the real boot sequence.
    if (options.exe.len == 0 && disc.present && bios_data.len == 0) {
        std::println(stderr, "disc boot requires a BIOS image");
        return 1;
    }

    // Explicit selection, then the host program header, then the disc license,
    // then the BIOS version string.
    ConsoleRegion region = options.region_set ? options.region
                                              : (disc.present ? disc.region : bios_region);
    if (!options.region_set && options.exe.len > 0) {
        region = region_from_exe(exe_data, region);
    }
    std::println("console region: {}", region_name(region));

    MachineConfig config{};
    config.bios = (u8 const*)bios_data.data;
    config.bios_len = bios_data.len;
    config.pad_input = host_pad_buttons;
    config.pad_input_ctx = &host_input;
    config.disc = disc.present ? &disc : nullptr;
    config.region = region;
    config.audio_sink = &host_input.sink;
    config.trace_cd = options.trace_cd;
    config.card_path[0] = options.card0;
    config.card_path[1] = options.card1;
    if (options.card1.len > 0) {
        config.card_present[1] = true;
    }
    Machine* machine = machine_create(persistent, config);
    DEFER(if (machine->gpu.trace_file) std::fclose(machine->gpu.trace_file));
    DEFER(machine_save_cards(machine));
    machine->gpu.filter_bilinear = options.bilinear_filter;
    machine->cache.enabled = !options.no_cache;
    machine->cache.paranoid = options.paranoid;

    DebugServer* debug = nullptr;
    if (options.debug_server.len > 0) {
        DebugServerConfig debug_config{};
        debug_config.address = options.debug_server;
        debug_config.wait = options.debug_wait;
        debug_config.break_at_entry = options.break_at_entry;
        debug_config.json = options.debug_json;
        debug = debug_server_create(persistent, machine, debug_config);
        if (!debug_server_start(debug)) {
            return 1;
        }
    }
    DEFER(debug_server_destroy(debug));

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

    // Device access trace. Assigned before the worker starts, so the device
    // callbacks and machine_run can read it without locking; closed after the
    // worker joins.
    TraceDev trace_dev{};
    if (options.trace_dev.len > 0) {
        char* path = str_to_cstr(persistent, options.trace_dev);
        if (!trace_dev_open(&trace_dev, path, options.trace_field)) {
            std::println(stderr, "could not open device trace: {}", options.trace_dev);
            return 1;
        }
        machine->trace_dev = &trace_dev;
        std::println("device trace: {} (field {})", options.trace_dev, options.trace_field);
    }
    DEFER(trace_dev_close(&trace_dev));

    Sideload sideload{};
    if (options.exe.len > 0) {
        sideload.exe_data = exe_data;
        // A supplied BIOS boots first so the program starts with a kernel; the
        // EXE is loaded when the boot reaches the sideload hook.
        sideload.pending = bios_data.len > 0;
        if (sideload.pending) {
            std::println("EXE {} sideloads after BIOS boot", options.exe);
        } else {
            if (!session_apply_sideload(machine, sideload.exe_data, debug, options.break_at_entry)) {
                return 1;
            }
        }
    } else if (disc.present) {
        // No host EXE: let the real BIOS shell read SYSTEM.CNF and load the
        // disc executable through the emulated CD-ROM.
        std::println("disc boot: BIOS shell");
        if (debug && options.break_at_entry) {
            debug_server_arm_ram_entry(debug);
        }
    } else {
        std::println("loaded BIOS: {}", options.bios);
    }

    if (options.exe.len > 0) {
        sideload.title = path_stem(options.exe);
    }
    if (sideload.title.len == 0 && disc.present) {
        sideload.title = disc_title(&disc);
    }

    int result =
        run(machine, options.headless, options.no_audio, options.audio_stats, options.precise,
            options.scale, persistent, sideload, &host_input, options.tag_dump, options.trace_field, debug,
            options.break_at_entry);
    machine->trace_dev = nullptr;
    return result;
}
