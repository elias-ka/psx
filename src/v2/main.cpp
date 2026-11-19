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
    bool trace_cd = false;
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
            std::println("Usage: {} [--headless] [--no-audio] [--scale N] [--trace-cd] "
                         "[--cd PATH] [--exe PATH] [BIOS path]",
                         argv[0]);
            std::println("  --headless   run without a window");
            std::println("  --no-audio   run without opening an audio device");
            std::println("  --scale N    window scale: 0 = largest whole multiple that fits, "
                         "1-8 explicit (default 0)");
            std::println("  --cd PATH    mount a disc image (.cue, .bin, or .iso)");
            std::println("  --trace-cd   log CD-ROM commands, responses, and sectors");
            std::println("  --exe PATH   load a PS-EXE instead of the shell (boots the BIOS first "
                         "when a BIOS path is given)");
            return 1;
        }
        if (arg == "--headless") {
            options->headless = true;
        } else if (arg == "--no-audio") {
            options->no_audio = true;
        } else if (arg == "--trace-cd") {
            options->trace_cd = true;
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

// Advances the boot-to-sideload handoff by one emulated step. The BIOS boot
// lands on the shared sideload hook, where the PS-EXE replaces the shell.
static SideloadStep sideload_step(Machine* machine, Sideload* sideload, u32* boot_budget) {
    if (!sideload->pending) {
        return SideloadStep::Continue;
    }
    if (harness_at_sideload_hook(machine->cpu.pc)) {
        sideload->pending = false;
        return apply_sideload(machine, sideload->exe_data) ? SideloadStep::Continue
                                                           : SideloadStep::Failed;
    }
    if (*boot_budget == 0) {
        std::println(stderr, "BIOS did not reach the sideload hook");
        return SideloadStep::Failed;
    }
    (*boot_budget)--;
    return SideloadStep::Continue;
}

struct HostInput {
    Frontend* frontend = nullptr;
    SpuAudioSink sink{};
};

// Supplied to the machine at construction. Before the window exists the BIOS is
// already probing the ports, so report an idle controller.
static u16 host_pad_buttons(void* ctx) {
    HostInput* input = (HostInput*)ctx;
    if (!input || !input->frontend) {
        return PAD_BUTTONS_RELEASED;
    }
    return frontend_pad_buttons(input->frontend);
}

static int run(Machine* machine, bool headless, bool no_audio, u32 scale, Arena* persistent,
               Sideload sideload, HostInput* host_input) {
    Tty tty{};
    u32 boot_budget = HARNESS_DEFAULT_BUDGET;

    if (headless) {
        // The BIOS TTY hook only fires while the CPU is at the call site, so it
        // has to be polled after every instruction.
        for (;;) {
            machine_step(machine);
            tty_poll_bios(&tty, &machine->cpu);
            flush_tty(&tty);
            if (sideload_step(machine, &sideload, &boot_budget) == SideloadStep::Failed) {
                return 1;
            }
        }
    }

    Frontend* frontend =
        frontend_create(persistent, &machine->gpu, scale, no_audio ? nullptr : &host_input->sink);
    if (!frontend) {
        return 1;
    }
    host_input->frontend = frontend;

    bool ok = true;
    while (frontend_pump(frontend)) {
        // Anchor the field deadline before emulation so the emulated field,
        // presentation, and any remaining sleep fit inside one field period.
        u64 frame_start = frontend_now_ns();
        do {
            machine_step(machine);
            tty_poll_bios(&tty, &machine->cpu);
            if (sideload_step(machine, &sideload, &boot_budget) == SideloadStep::Failed) {
                ok = false;
                break;
            }
        } while (!machine->gpu.frame_ready);
        if (!ok) {
            break;
        }
        machine->gpu.frame_ready = false;
        flush_tty(&tty);

        frontend_present(frontend);
        frontend_pace(frame_start + gpu_field_duration_ns(&machine->gpu));
    }

    frontend_destroy(frontend);
    host_input->frontend = nullptr;
    return ok ? 0 : 1;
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
    } else {
        std::println("loaded BIOS: {}", options.bios);
    }

    int result = run(machine, options.headless, options.no_audio, options.scale, persistent, sideload,
                     &host_input);

    disc_unload(&disc);
    arena_destroy(persistent);
    return result;
}
