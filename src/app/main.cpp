#include "base.h"
#include "frontend_sdl.h"
#include "gpu.h"
#include "launch.h"
#include "machine.h"
#include "options.h"
#include "session.h"

#include <print>

// Supplied to the machine at construction. Before the window exists the BIOS is
// already probing the ports, so report an idle controller. The worker reads the
// snapshot the main thread publishes; it never touches SDL input state.
struct HostInput {
    Frontend* frontend = nullptr;
    SpuAudioSink sink{};
};

static u16 host_pad_buttons(void* ctx) {
    HostInput* input = (HostInput*)ctx;
    if (!input || !input->frontend) {
        return PAD_BUTTONS_RELEASED;
    }
    return frontend_pad_state(input->frontend);
}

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

int main(int argc, char** argv) {
    Options options;
    int parsed = options_parse(argc, argv, FrontendKind::App, &options);
    if (parsed > 0) {
        return 0;
    }
    if (parsed < 0) {
        return 1;
    }
    if (options.bios.len == 0 && options.exe.len == 0 && options.cd.len == 0) {
        std::println(stderr, "no BIOS, disc, or executable path provided");
        return 1;
    }

    HostInput host_input{};
    LaunchHost launch_host{};
    launch_host.pad_input = host_pad_buttons;
    launch_host.pad_input_ctx = &host_input;
    launch_host.audio_sink = &host_input.sink;

    Launch launch{};
    if (!launch_prepare(options, launch_host, &launch)) {
        launch_finish(&launch);
        return 1;
    }
    DEFER({ launch_finish(&launch); });

    Frontend* frontend =
        frontend_create(launch.persistent, &launch.machine->gpu, options.scale, launch.title,
                        options.no_audio ? nullptr : &host_input.sink);
    if (!frontend) {
        return 1;
    }
    host_input.frontend = frontend;
    frontend_audio_stats_enable(frontend, options.audio_stats);
    frontend_stats_enable(frontend, options.stats);
    u64 emulation_start = frontend_now_ns();

    // With a playback device the SPU follows the device's queue instead of the
    // field loop. A --no-audio run keeps the deterministic clock.
    machine_set_spu_clock(launch.machine,
                          host_input.sink.queued ? SpuClock::Host : SpuClock::Cycle);

    SessionConfig config{};
    config.machine = launch.machine;
    config.debug = launch.debug;
    config.exe_data = launch.exe_data;
    config.sideload_pending = launch.sideload_pending;
    config.precise = options.precise;
    config.break_at_entry = options.break_at_entry;
    config.tag_dump_path = options.tag_dump;
    config.tag_dump_field = options.trace_field;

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
        host_input.frontend = nullptr;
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
    host_input.frontend = nullptr;

    if (options.audio_stats) {
        f64 wall = (f64)(emulation_end - emulation_start) / 1'000'000'000.0;
        f64 emulated = (f64)launch.machine->cpu.cycles_total / (f64)GPU_CPU_CLOCK_HZ;
        f64 field_ms = (f64)gpu_field_duration_ns(&launch.machine->gpu) / 1'000'000.0;
        bool pal = (launch.machine->gpu.status & (1u << 20)) != 0;
        std::println("emulation: wall={:.2f}s emulated={:.2f}s cpu_rate={:.2f}x clock={} "
                     "video={} field_ms={:.2f} frames={} fps={:.1f}",
                     wall, emulated, wall > 0.0 ? emulated / wall : 0.0,
                     launch.machine->spu_clock == SpuClock::Host ? "host" : "cycle",
                     pal ? "PAL" : "NTSC", field_ms, host.result.fields,
                     wall > 0.0 ? (f64)host.result.fields / wall : 0.0);
    }
    return host.result.ok ? 0 : 1;
}
