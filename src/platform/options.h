#pragma once

#include "base.h"
#include "fastmem_mode.h"
#include "jit_mode.h"
#include "region.h"

// Parsed command-line options shared by the headless CLI and the windowed
// application. Callers choose which frontend's option set is accepted.
struct Options {
    Str bios;
    Str exe;
    Str cd;
    Str card0;
    Str card1;
    ConsoleRegion region = ConsoleRegion::America;
    bool region_set = false;
    u32 scale = 2; // 2 = base image x2; 0 = largest whole multiple that fits the desktop
    bool no_audio = false;
    bool audio_stats = false;
    // Window-title frame readout: fields/s, per-frame time, audio cushion.
    bool stats = false;
    bool precise = false;
    bool no_cache = false;
    bool paranoid = false;
    JitMode jit = JitMode::Auto;
    FastmemMode fastmem = FastmemMode::Auto;
    // Window presentation choices that live only in the application.
    bool fullscreen = false;
    u32 volume = 100; // percent
    bool trace_cd = false;
    // Texture filtering is a presentation choice, not emulated GPU behavior.
    // Four-tap filtering inside the rasterizer costs about a third of the frame
    // and filters before blending, so nearest is the default.
    bool bilinear_filter = false;
    Str trace_gpu;
    Str trace_dev;
    Str tag_dump;
    u32 trace_field = 0;
    Str debug_server;
    bool debug_json = false;
    bool debug_wait = false;
    bool break_at_entry = false;
};

enum class FrontendKind {
    Cli,
    App,
};

// Returns 1 when help was printed, -1 on error, and 0 to continue.
int options_parse(int argc, char** argv, FrontendKind frontend, Options* options);
