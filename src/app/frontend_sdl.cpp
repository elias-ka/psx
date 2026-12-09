#include "frontend_sdl.h"
#include "log.h"
#include "ui.h"

#include "gpu.h"
#include "pad.h"

#include "psx/version.h"

#include <SDL3/SDL.h>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

struct Frontend {
    SDL_Window* window;
    SDL_Renderer* renderer;
    SDL_Texture* texture;
    SDL_AudioStream* audio;
    SpuAudioSink* sink;
    u32* rgba; // worker-private conversion buffer
    Gpu const* gpu;
    Arena* arena; // owns the title and the conversion buffers
    bool has_content;
    // Main thread only: a drained event or explicit invalidation means the
    // next present has something new to draw even without a published frame.
    bool present_dirty;
    u32 output_width;
    u32 output_height;
    FrontendWindowPlacement window_placement; // last windowed geometry; never a fullscreen size

    // Published frame. `frame` and its dimensions are guarded by `frame_mutex`;
    // `has_frame` says whether the newest publication is still unpresented.
    SDL_Mutex* frame_mutex;
    u32* frame;
    u32 frame_width;
    u32 frame_height;
    SDL_AtomicInt has_frame;
    SDL_AtomicInt frame_event_pending;

    // Controller state sampled on the main thread and read by the worker.
    SDL_AtomicInt pad_buttons;

    // Shell overlay. `ui_draw` runs on the main thread once per presented
    // frame, after the game picture, in window coordinates.
    bool imgui;
    void (*ui_draw)(void* ctx);
    void* ui_ctx;
    void (*on_drop)(void* ctx, Str path);
    void* drop_ctx;

    // Worker lifecycle.
    SDL_Thread* worker;
    SDL_AtomicInt running;
    SDL_AtomicInt failed;

    // Optional frame-o-meter (`--stats`). The emulation thread counts published
    // frames; the presenting thread turns the count into a rate and shows it in
    // the window title, so a slow scene reports a number instead of a feeling.
    bool stats;
    Str base_title;
    SDL_AtomicInt stats_frames;
    u64 stats_last_ns;
    u32 stats_last_frames;

    // Queue health for `--audio-stats`. Zero-filled until the device opens.
    u32 audio_min_queued;
    u32 audio_max_queued;
    u64 audio_frames;
    u32 audio_empty_pushes;
    u32 audio_trims;
    u32 audio_trimmed_frames;
    u64 audio_requests;
    u64 audio_requested_frames;
    char const* audio_driver;
    int audio_device_rate;
    bool audio_primed;
    bool audio_stats;
};

// SDL converts from the SPU's 44.1 kHz to whatever the device runs at, so the
// core never needs a resampler.
static constexpr u32 FRONTEND_AUDIO_RATE = 44100;
static constexpr u32 FRONTEND_AUDIO_CHANNELS = 2;

// Three NTSC fields (~50 ms) of cushion. The producer is the emulation thread,
// so the target has to cover one slow field; a two-field target underruns when
// a field takes longer than 33 ms. The maximum bounds latency and trim work.
static constexpr u32 FRONTEND_AUDIO_TARGET_FRAMES = 2205;
static constexpr u32 FRONTEND_AUDIO_MAX_FRAMES = 4410;
static constexpr u32 FRONTEND_AUDIO_FRAME_BYTES = FRONTEND_AUDIO_CHANNELS * (u32)sizeof(s16);

static u32 frontend_audio_queued(Frontend* frontend) {
    if (!frontend || !frontend->audio) {
        return 0;
    }
    int bytes = SDL_GetAudioStreamQueued(frontend->audio);
    return bytes > 0 ? (u32)bytes / FRONTEND_AUDIO_FRAME_BYTES : 0;
}

static u32 frontend_audio_queued_query(void* ctx) { return frontend_audio_queued((Frontend*)ctx); }

// Discards the oldest queued audio instead of resetting the stream. A whole
// stream reset produces a discontinuity in every queued sample at once; a
// single short gap at the queue head is far less audible.
static void frontend_audio_trim(Frontend* frontend, u32 queued_frames) {
    if (queued_frames <= FRONTEND_AUDIO_TARGET_FRAMES) {
        return;
    }
    u32 discard = queued_frames - FRONTEND_AUDIO_TARGET_FRAMES;
    s16 scratch[256 * FRONTEND_AUDIO_CHANNELS];
    while (discard > 0) {
        u32 chunk_frames = discard < 256 ? discard : 256;
        int got = SDL_GetAudioStreamData(frontend->audio, scratch,
                                         (int)(chunk_frames * FRONTEND_AUDIO_FRAME_BYTES));
        if (got <= 0) {
            return;
        }
        u32 got_frames = (u32)got / FRONTEND_AUDIO_FRAME_BYTES;
        if (got_frames == 0) {
            return;
        }
        if (got_frames > discard) {
            got_frames = discard;
        }
        discard -= got_frames;
        frontend->audio_trimmed_frames += got_frames;
        frontend->audio_trims++;
    }
}

static void frontend_audio_push(void* ctx, s16 const* frames, u32 frame_count) {
    Frontend* frontend = (Frontend*)ctx;
    if (!frontend || !frontend->audio) {
        return;
    }

    u32 queued = frontend_audio_queued(frontend);
    if (queued > 0) {
        frontend->audio_primed = true;
    }
    if (frontend->audio_primed) {
        if (queued < frontend->audio_min_queued) {
            frontend->audio_min_queued = queued;
        }
        if (queued == 0) {
            frontend->audio_empty_pushes++;
        }
    }
    if (queued > FRONTEND_AUDIO_MAX_FRAMES) {
        frontend_audio_trim(frontend, queued);
    }

    SDL_PutAudioStreamData(frontend->audio, frames,
                           (int)(frame_count * FRONTEND_AUDIO_FRAME_BYTES));
    frontend->audio_frames += frame_count;

    queued = frontend_audio_queued(frontend);
    if (queued > frontend->audio_max_queued) {
        frontend->audio_max_queued = queued;
    }
}

// Frames to generate before the next field: enough to return the queue to the
// target, or zero when it is already there. Also enforces the latency ceiling.
u32 frontend_audio_wanted(Frontend* frontend) {
    if (!frontend || !frontend->audio) {
        return 0;
    }
    u32 queued = frontend_audio_queued(frontend);
    if (queued > FRONTEND_AUDIO_MAX_FRAMES) {
        frontend_audio_trim(frontend, queued);
        queued = frontend_audio_queued(frontend);
    }
    frontend->audio_requests++;
    if (queued >= FRONTEND_AUDIO_TARGET_FRAMES) {
        return 0;
    }
    u32 want = FRONTEND_AUDIO_TARGET_FRAMES - queued;
    frontend->audio_requested_frames += want;
    return want;
}

void frontend_audio_stats_enable(Frontend* frontend, bool enabled) {
    if (frontend) {
        frontend->audio_stats = enabled;
    }
}

void frontend_stats_enable(Frontend* frontend, bool enabled) {
    if (frontend) {
        frontend->stats = enabled;
    }
}

void frontend_set_ui(Frontend* frontend, void (*draw)(void* ctx), void* ctx) {
    if (!frontend) {
        return;
    }
    frontend->ui_draw = draw;
    frontend->ui_ctx = ctx;
}

void frontend_set_drop_handler(Frontend* frontend, void (*on_drop)(void*, Str path), void* ctx) {
    if (!frontend) {
        return;
    }
    frontend->on_drop = on_drop;
    frontend->drop_ctx = ctx;
}

// While a session is paused the device stops consuming, so the queued cushion
// survives the pause instead of draining into an underrun.
void frontend_audio_pause(Frontend* frontend) {
    if (frontend && frontend->audio) {
        SDL_PauseAudioStreamDevice(frontend->audio);
    }
}

void frontend_audio_resume(Frontend* frontend) {
    if (frontend && frontend->audio) {
        (void)SDL_ResumeAudioStreamDevice(frontend->audio);
    }
}

void frontend_clear_content(Frontend* frontend) {
    if (frontend) {
        frontend->has_content = false;
        frontend->present_dirty = true;
    }
}

// The largest whole multiple of the base image that fits the primary
// display's usable bounds, at least 1. A requested scale of 0 (fit) or one
// that would not fit is reduced to it.
static u32 frontend_fit_scale(u32 base_width, u32 base_height, u32 requested) {
    if (base_width == 0 || base_height == 0) {
        return 1;
    }
    u32 fit = 1;
    SDL_Rect bounds{};
    if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &bounds) && bounds.w > 0 &&
        bounds.h > 0) {
        u32 fit_x = (u32)bounds.w / base_width;
        u32 fit_y = (u32)bounds.h / base_height;
        fit = fit_x < fit_y ? fit_x : fit_y;
        if (fit == 0) {
            fit = 1;
        }
    }
    return (requested == 0 || requested > fit) ? fit : requested;
}

// Refreshes the remembered windowed placement from the window. Fullscreen,
// minimized, and maximized states are skipped so their sizes never become the
// geometry a later windowed run reopens at.
static void frontend_refresh_window_placement(Frontend* frontend) {
    if (!frontend || !frontend->window) {
        return;
    }
    SDL_WindowFlags flags = SDL_GetWindowFlags(frontend->window);
    if ((flags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_MAXIMIZED)) != 0) {
        return;
    }
    int x = 0, y = 0, width = 0, height = 0;
    if (SDL_GetWindowPosition(frontend->window, &x, &y) &&
        SDL_GetWindowSize(frontend->window, &width, &height) && width > 0 && height > 0) {
        frontend->window_placement = {true, x, y, (u32)width, (u32)height};
    }
}

void frontend_window_geometry(Frontend* frontend, FrontendWindowPlacement* out) {
    if (frontend && out) {
        *out = frontend->window_placement;
    }
}

void frontend_set_scale(Frontend* frontend, u32 scale) {
    if (!frontend || !frontend->window || frontend->output_width == 0 ||
        frontend->output_height == 0) {
        return;
    }
    u32 effective = frontend_fit_scale(frontend->output_width, frontend->output_height, scale);
    SDL_SetWindowSize(frontend->window, (int)(frontend->output_width * effective),
                      (int)(frontend->output_height * effective));
    frontend_refresh_window_placement(frontend);
}

void frontend_set_fullscreen(Frontend* frontend, bool enabled) {
    if (frontend) {
        (void)SDL_SetWindowFullscreen(frontend->window, enabled);
    }
}

void frontend_set_vsync(Frontend* frontend, bool enabled) {
    if (frontend && frontend->renderer) {
        (void)SDL_SetRenderVSync(frontend->renderer, enabled ? 1 : 0);
    }
}

void frontend_set_volume(Frontend* frontend, u32 volume) {
    if (!frontend || !frontend->audio) {
        return;
    }
    f32 gain = volume > 100 ? 1.0f : (f32)volume / 100.0f;
    (void)SDL_SetAudioStreamGain(frontend->audio, gain);
}

struct DialogRequest {
    void (*on_file)(void*, Str path);
    void* ctx;
};

static void SDLCALL dialog_trampoline(void* userdata, char const* const* files, int) {
    DialogRequest* request = (DialogRequest*)userdata;
    if (!request || !request->on_file) {
        return;
    }
    if (!files) {
        // SDL reports a failed dialog (no portal, no COM, and so on) as a null
        // list, and cancel as an empty list. The caller is told either way so it
        // can clear its pending state.
        LOG_ERROR(Shell, "file dialog failed: {}", SDL_GetError());
        request->on_file(request->ctx, Str{});
        return;
    }
    if (!files[0]) {
        request->on_file(request->ctx, Str{});
        return;
    }
    request->on_file(request->ctx, str_from_cstr(files[0]));
}

void frontend_open_file_dialog(Frontend* frontend, FrontendFileFilter const* filters,
                               u32 filter_count, void (*on_file)(void*, Str path), void* ctx) {
    if (!frontend || !on_file) {
        return;
    }

    SDL_DialogFileFilter* sdl_filters = nullptr;
    if (filter_count > 0) {
        sdl_filters = push_array(frontend->arena, SDL_DialogFileFilter, (iz)filter_count);
        for (u32 i = 0; i < filter_count; i++) {
            sdl_filters[i].name = filters[i].name;
            sdl_filters[i].pattern = filters[i].pattern;
        }
    }

    // The request outlives this call because the dialog completes from the
    // event loop. One small allocation per dialog from the frontend arena.
    DialogRequest* request = push_struct(frontend->arena, DialogRequest);
    request->on_file = on_file;
    request->ctx = ctx;

    SDL_ShowOpenFileDialog(dialog_trampoline, request, frontend->window, sdl_filters,
                           (int)filter_count, nullptr, false);
}

static void frontend_audio_open(Frontend* frontend, SpuAudioSink* sink) {
    SDL_AudioSpec spec{
        .format = SDL_AUDIO_S16,
        .channels = FRONTEND_AUDIO_CHANNELS,
        .freq = (int)FRONTEND_AUDIO_RATE,
    };

    frontend->audio =
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!frontend->audio) {
        LOG_ERROR(Shell, "SDL_OpenAudioDeviceStream failed: {}", SDL_GetError());
        return;
    }

    frontend->audio_min_queued = ~0u;
    frontend->audio_max_queued = 0;
    frontend->audio_frames = 0;
    frontend->audio_empty_pushes = 0;
    frontend->audio_trims = 0;
    frontend->audio_trimmed_frames = 0;
    frontend->audio_requests = 0;
    frontend->audio_requested_frames = 0;
    frontend->audio_primed = false;

    static const s16 silence[SPU_STAGE_FRAMES * FRONTEND_AUDIO_CHANNELS] = {};
    static constexpr u32 CHUNK_FRAMES = SPU_STAGE_FRAMES;
    u32 remaining = FRONTEND_AUDIO_TARGET_FRAMES;
    while (remaining > 0) {
        u32 chunk = remaining < CHUNK_FRAMES ? remaining : CHUNK_FRAMES;
        SDL_PutAudioStreamData(frontend->audio, silence, (int)(chunk * FRONTEND_AUDIO_FRAME_BYTES));
        remaining -= chunk;
    }
    if (!SDL_ResumeAudioStreamDevice(frontend->audio)) {
        LOG_ERROR(Shell, "SDL_ResumeAudioStreamDevice failed: {}", SDL_GetError());
        SDL_DestroyAudioStream(frontend->audio);
        frontend->audio = nullptr;
        return;
    }
    frontend->audio_driver = SDL_GetCurrentAudioDriver();
    SDL_AudioSpec device_spec{};
    frontend->audio_device_rate =
        SDL_GetAudioStreamFormat(frontend->audio, nullptr, &device_spec) ? device_spec.freq : 0;

    frontend->sink = sink;
    sink->push = frontend_audio_push;
    sink->queued = frontend_audio_queued_query;
    sink->ctx = frontend;
}

static void frontend_audio_close(Frontend* frontend) {
    if (frontend->sink) {
        frontend->sink->push = nullptr;
        frontend->sink->queued = nullptr;
        frontend->sink->ctx = nullptr;
        frontend->sink = nullptr;
    }
    if (frontend->audio_stats && frontend->audio_frames > 0) {
        u32 minimum = frontend->audio_min_queued == ~0u ? 0 : frontend->audio_min_queued;
        LOG_INFO(Shell,
                 "audio: frames={} depth={}..{} target={} empty_pushes={} trims={} "
                 "trimmed_frames={} requests={} requested_frames={} driver={} device_rate={}",
                 frontend->audio_frames, minimum, frontend->audio_max_queued,
                 FRONTEND_AUDIO_TARGET_FRAMES, frontend->audio_empty_pushes, frontend->audio_trims,
                 frontend->audio_trimmed_frames, frontend->audio_requests,
                 frontend->audio_requested_frames,
                 frontend->audio_driver ? frontend->audio_driver : "none",
                 frontend->audio_device_rate);
    }
    if (frontend->audio) {
        SDL_DestroyAudioStream(frontend->audio);
        frontend->audio = nullptr;
    }
}

// The source is intended for a 4:3 television, so widen narrow displays and
// derive the output height from the resulting width.
static void display_output_size(u32 frame_width, u32 frame_height, u32* width, u32* height) {
    u32 wide = frame_height * 4 / 3;
    u32 out_width = frame_width > wide ? frame_width : wide;
    *width = out_width;
    *height = out_width * 3 / 4;
}

// Dear ImGui is initialized against the renderer so the shell can draw in
// window coordinates, the same space the game picture is fitted into.

static bool frontend_ui_init(Frontend* frontend) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ui_apply_style();

    ImGuiIO& io = ImGui::GetIO();
    // psx.ini is the application's file; ImGui must not create one of its own.
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    // Scale the shell with the window's pixel height, so a 4K desktop gets
    // proportionally larger text instead of 16 px on a huge screen. The height
    // already reflects the monitor's DPI, so this covers both.
    int pixel_width = 0;
    int pixel_height = 0;
    SDL_GetWindowSizeInPixels(frontend->window, &pixel_width, &pixel_height);
    f32 ui_scale = (f32)pixel_height / 900.0f;
    if (ui_scale < 1.0f) {
        ui_scale = 1.0f;
    }
    if (ui_scale > 3.0f) {
        ui_scale = 3.0f;
    }
    ui_load_fonts(frontend->arena, ui_scale);
    if (!ImGui_ImplSDL3_InitForSDLRenderer(frontend->window, frontend->renderer)) {
        LOG_ERROR(Shell, "ImGui_ImplSDL3_InitForSDLRenderer failed: {}", SDL_GetError());
        ImGui::DestroyContext();
        return false;
    }
    if (!ImGui_ImplSDLRenderer3_Init(frontend->renderer)) {
        LOG_ERROR(Shell, "ImGui_ImplSDLRenderer3_Init failed: {}", SDL_GetError());
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        return false;
    }
    frontend->imgui = true;
    return true;
}

static void frontend_ui_shutdown(Frontend* frontend) {
    if (!frontend->imgui) {
        return;
    }
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    frontend->imgui = false;
}

// The title names the build first: `psx <version>` in the launcher and
// `psx <version> | <game>` while a game runs. The stats readout appends to
// whichever one is current.
static Str compose_title(Arena* arena, Str title) {
    return title.len > 0 ? str_concat(arena, str_from_cstr("psx " PSX_VERSION " | "), title)
                         : str_from_cstr("psx " PSX_VERSION);
}

Frontend* frontend_create(Arena* arena, u32 scale, bool scale_requested,
                          FrontendWindowPlacement const* saved, Str title, SpuAudioSink* sink) {
    CHECK(arena);

    Str window_title = compose_title(arena, title);
    char* window_title_c = str_to_cstr(arena, window_title);

    Frontend* frontend = push_struct(arena, Frontend);
    frontend->arena = arena;
    frontend->base_title = window_title;
    SDL_SetAtomicInt(&frontend->stats_frames, 0);
    frontend->rgba = push_array(arena, u32, GPU_VRAM_PIXELS);
    frontend->frame = push_array(arena, u32, GPU_VRAM_PIXELS);
    SDL_SetAtomicInt(&frontend->pad_buttons, (int)PAD_BUTTONS_RELEASED);
    frontend->present_dirty = true;

    // Before a machine exists the shell is sized against the default 320x240
    // base image; the first published frame adopts the real display area.
    display_output_size(320, 240, &frontend->output_width, &frontend->output_height);
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        LOG_ERROR(Shell, "SDL_Init failed: {}", SDL_GetError());
        return nullptr;
    }
    bool keep = false;
    DEFER({
        if (!keep)
            frontend_destroy(frontend);
    });

    // Resolve the opening placement. Saved geometry wins unless this run
    // asked for a scale explicitly; the scale path sizes against the 320x240
    // placeholder base image, reduced to fit the usable desktop.
    u32 initial_width = frontend->output_width * 2;
    u32 initial_height = frontend->output_height * 2;
    s32 initial_x = (s32)SDL_WINDOWPOS_CENTERED;
    s32 initial_y = (s32)SDL_WINDOWPOS_CENTERED;
    bool const use_saved = saved && saved->has_geometry && saved->width > 0 && saved->height > 0 &&
                           !scale_requested;
    if (use_saved) {
        initial_width = saved->width < 320 ? 320 : saved->width;
        initial_height = saved->height < 240 ? 240 : saved->height;

        // Keep the saved position only when the rect intersects some display;
        // otherwise recenter on the primary display at the clamped size.
        SDL_Rect matched{};
        bool have_match = false;
        int display_count = 0;
        SDL_DisplayID* displays = SDL_GetDisplays(&display_count);
        if (displays) {
            for (int index = 0; index < display_count; index++) {
                SDL_Rect bounds{};
                if (!SDL_GetDisplayUsableBounds(displays[index], &bounds) || bounds.w <= 0 ||
                    bounds.h <= 0) {
                    continue;
                }
                bool const intersects =
                    (s64)saved->x < (s64)bounds.x + bounds.w &&
                    (s64)saved->x + initial_width > bounds.x &&
                    (s64)saved->y < (s64)bounds.y + bounds.h &&
                    (s64)saved->y + initial_height > bounds.y;
                if (intersects) {
                    matched = bounds;
                    have_match = true;
                    break;
                }
            }
            SDL_free(displays);
        }
        SDL_Rect primary{};
        bool const have_primary =
            SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &primary) && primary.w > 0 &&
            primary.h > 0;
        SDL_Rect const* home = have_match ? &matched : (have_primary ? &primary : nullptr);
        if (home) {
            if (initial_width > (u32)home->w && home->w >= 320) {
                initial_width = (u32)home->w;
            }
            if (initial_height > (u32)home->h && home->h >= 240) {
                initial_height = (u32)home->h;
            }
            if (have_match) {
                initial_x = saved->x;
                initial_y = saved->y;
            } else {
                initial_x = initial_width < (u32)home->w
                                ? home->x + (s32)((u32)home->w - initial_width) / 2
                                : home->x;
                initial_y = initial_height < (u32)home->h
                                ? home->y + (s32)((u32)home->h - initial_height) / 2
                                : home->y;
            }
        } else {
            initial_x = saved->x;
            initial_y = saved->y;
        }
    } else {
        u32 const effective =
            frontend_fit_scale(frontend->output_width, frontend->output_height, scale);
        initial_width = frontend->output_width * effective;
        initial_height = frontend->output_height * effective;
    }

    SDL_PropertiesID window_props = SDL_CreateProperties();
    if (window_props == 0) {
        LOG_ERROR(Shell, "SDL_CreateProperties failed: {}", SDL_GetError());
        return nullptr;
    }
    (void)SDL_SetStringProperty(window_props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, window_title_c);
    (void)SDL_SetNumberProperty(window_props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, initial_width);
    (void)SDL_SetNumberProperty(window_props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, initial_height);
    (void)SDL_SetNumberProperty(window_props, SDL_PROP_WINDOW_CREATE_X_NUMBER, initial_x);
    (void)SDL_SetNumberProperty(window_props, SDL_PROP_WINDOW_CREATE_Y_NUMBER, initial_y);
    (void)SDL_SetBooleanProperty(window_props, SDL_PROP_WINDOW_CREATE_RESIZABLE_BOOLEAN, true);
    frontend->window = SDL_CreateWindowWithProperties(window_props);
    SDL_DestroyProperties(window_props);
    if (!frontend->window) {
        LOG_ERROR(Shell, "SDL_CreateWindowWithProperties failed: {}", SDL_GetError());
        return nullptr;
    }

    SDL_PropertiesID renderer_props = SDL_CreateProperties();
    if (renderer_props == 0) {
        LOG_ERROR(Shell, "SDL_CreateProperties failed: {}", SDL_GetError());
        return nullptr;
    }
    (void)SDL_SetPointerProperty(renderer_props, SDL_PROP_RENDERER_CREATE_WINDOW_POINTER,
                                 frontend->window);
    frontend->renderer = SDL_CreateRendererWithProperties(renderer_props);
    SDL_DestroyProperties(renderer_props);
    if (!frontend->renderer) {
        LOG_ERROR(Shell, "SDL_CreateRendererWithProperties failed: {}", SDL_GetError());
        return nullptr;
    }
    (void)SDL_SetRenderVSync(frontend->renderer, 1);

    // The window floor is fixed; it does not track the base image, so a
    // display-mode change can never grow the window. Below one whole multiple
    // of the base image the picture is fitted fractionally instead (see
    // frontend_present).
    (void)SDL_SetWindowMinimumSize(frontend->window, 320, 240);
    frontend_refresh_window_placement(frontend);

    if (!frontend_ui_init(frontend)) {
        return nullptr;
    }
    frontend->texture =
        SDL_CreateTexture(frontend->renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                          GPU_VRAM_WIDTH, GPU_VRAM_HEIGHT);
    if (!frontend->texture) {
        LOG_ERROR(Shell, "SDL_CreateTexture failed: {}", SDL_GetError());
        return nullptr;
    }
    SDL_SetTextureScaleMode(frontend->texture, SDL_SCALEMODE_NEAREST);
    frontend->frame_mutex = SDL_CreateMutex();
    if (!frontend->frame_mutex) {
        LOG_ERROR(Shell, "SDL_CreateMutex failed: {}", SDL_GetError());
        return nullptr;
    }
    if (sink) {
        frontend_audio_open(frontend, sink);
    }

    keep = true;
    return frontend;
}

void frontend_destroy(Frontend* frontend) {
    if (!frontend) {
        return;
    }
    frontend_stop_worker(frontend);
    frontend_audio_close(frontend);
    frontend_ui_shutdown(frontend);
    if (frontend->frame_mutex) {
        SDL_DestroyMutex(frontend->frame_mutex);
        frontend->frame_mutex = nullptr;
    }
    if (frontend->texture) {
        SDL_DestroyTexture(frontend->texture);
        frontend->texture = nullptr;
    }
    if (frontend->renderer) {
        SDL_DestroyRenderer(frontend->renderer);
        frontend->renderer = nullptr;
    }
    if (frontend->window) {
        SDL_DestroyWindow(frontend->window);
        frontend->window = nullptr;
    }
    SDL_Quit();
}

bool frontend_wait(Frontend* frontend) {
    CHECK(frontend);

    SDL_Event event;
    bool drained = false;
    if (SDL_WaitEventTimeout(&event, 100)) {
        for (;;) {
            drained = true;
            if (frontend->imgui) {
                ImGui_ImplSDL3_ProcessEvent(&event);
            }
            if (event.type == SDL_EVENT_DROP_FILE && frontend->on_drop && event.drop.data) {
                frontend->on_drop(frontend->drop_ctx, str_from_cstr(event.drop.data));
            }
            if (event.type == SDL_EVENT_WINDOW_RESIZED || event.type == SDL_EVENT_WINDOW_MOVED) {
                frontend_refresh_window_placement(frontend);
            }
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                return false;
            }
            if (event.type == SDL_EVENT_USER) {
                SDL_SetAtomicInt(&frontend->frame_event_pending, 0);
            }
            if (!SDL_PollEvent(&event)) {
                break;
            }
        }
    }

    if (drained) {
        frontend->present_dirty = true;
    }
    SDL_SetAtomicInt(&frontend->pad_buttons, (int)frontend_pad_buttons(frontend));
    return true;
}

u16 frontend_pad_state(Frontend* frontend) {
    if (!frontend) {
        return PAD_BUTTONS_RELEASED;
    }
    return (u16)SDL_GetAtomicInt(&frontend->pad_buttons);
}

void frontend_set_gpu(Frontend* frontend, Gpu const* gpu) {
    if (frontend) {
        frontend->gpu = gpu;
    }
}

void frontend_set_title(Frontend* frontend, Str title) {
    if (!frontend) {
        return;
    }
    Str window_title = compose_title(frontend->arena, title);
    frontend->base_title = window_title;
    char* text = str_to_cstr(frontend->arena, window_title);
    SDL_SetWindowTitle(frontend->window, text);
}

void frontend_capture(Frontend* frontend) {
    CHECK(frontend);
    if (!frontend->frame_mutex) {
        return;
    }

    // Convert only the active rectangle so horizontally wrapping displays form
    // a contiguous image. PS1 display pixels are either RGB555 or three-byte
    // 24bpp, selected by GP1(08). ps1_docs/gpu/video-memory-vram.md
    GpuDisplayArea area = gpu_display_area(frontend->gpu);
    for (u32 y = 0; y < area.height; y++) {
        gpu_display_row(frontend->gpu, area, y, frontend->rgba + (iz)y * area.width);
    }

    SDL_LockMutex(frontend->frame_mutex);
    mem_copy(frontend->frame, frontend->rgba, (iz)area.width * (iz)area.height * (iz)sizeof(u32));
    frontend->frame_width = area.width;
    frontend->frame_height = area.height;
    SDL_SetAtomicInt(&frontend->has_frame, 1);
    SDL_UnlockMutex(frontend->frame_mutex);

    SDL_AddAtomicInt(&frontend->stats_frames, 1);

    // One wake is enough: the presenter always takes the newest frame.
    if (SDL_GetAtomicInt(&frontend->frame_event_pending) == 0) {
        SDL_SetAtomicInt(&frontend->frame_event_pending, 1);
        SDL_Event event{};
        event.type = SDL_EVENT_USER;
        if (!SDL_PushEvent(&event)) {
            SDL_SetAtomicInt(&frontend->frame_event_pending, 0);
        }
    }
}

// Turns the published-frame counter into a rate for the window title. Runs on
// the presenting thread a couple of times a second, so the arithmetic and the
// window call stay off the emulation path.
static void frontend_stats_tick(Frontend* frontend) {
    if (!frontend->stats) {
        return;
    }
    u64 now = (u64)SDL_GetTicksNS();
    if (frontend->stats_last_ns == 0) {
        frontend->stats_last_ns = now;
        frontend->stats_last_frames = (u32)SDL_GetAtomicInt(&frontend->stats_frames);
        return;
    }
    u64 elapsed_ns = now - frontend->stats_last_ns;
    if (elapsed_ns < 500'000'000u) {
        return;
    }
    u32 frames = (u32)SDL_GetAtomicInt(&frontend->stats_frames);
    u32 delta = frames - frontend->stats_last_frames;
    f64 seconds = (f64)elapsed_ns / 1e9;
    f64 fps = (f64)delta / seconds;
    f64 ms = delta ? seconds * 1000.0 / (f64)delta : 0.0;
    f64 audio_ms = (f64)frontend_audio_queued(frontend) * 1000.0 / (f64)FRONTEND_AUDIO_RATE;

    char title[256];
    std::snprintf(title, sizeof(title), "%.*s | %.1f fps  %.1f ms/frame  audio %.0f ms",
                  (int)frontend->base_title.len, frontend->base_title.data, fps, ms, audio_ms);
    SDL_SetWindowTitle(frontend->window, title);

    frontend->stats_last_ns = now;
    frontend->stats_last_frames = frames;
}

bool frontend_present(Frontend* frontend) {
    CHECK(frontend);

    if ((SDL_GetWindowFlags(frontend->window) & SDL_WINDOW_MINIMIZED) != 0) {
        return false;
    }
    if (!frontend->frame_mutex) {
        return false;
    }
    // Nothing new to draw: skip the vsync-blocked present so the main thread
    // stays responsive to input instead of re-presenting the same picture.
    if (SDL_GetAtomicInt(&frontend->has_frame) == 0 && !frontend->present_dirty) {
        return true;
    }

    // Upload only a newly published frame. Without one the last uploaded frame
    // stays on the texture, so a paused or pre-boot window still presents the
    // shell over it.
    bool has_frame = false;
    u32 frame_width = 0;
    u32 frame_height = 0;

    SDL_LockMutex(frontend->frame_mutex);
    if (SDL_GetAtomicInt(&frontend->has_frame)) {
        // Clear before the upload so a frame published while this one is being
        // copied is not lost.
        SDL_SetAtomicInt(&frontend->has_frame, 0);
        has_frame = true;
        frame_width = frontend->frame_width;
        frame_height = frontend->frame_height;

        SDL_Rect lock_rect{0, 0, (int)frame_width, (int)frame_height};
        void* pixels = nullptr;
        int pitch = 0;
        if (!SDL_LockTexture(frontend->texture, &lock_rect, &pixels, &pitch)) {
            SDL_UnlockMutex(frontend->frame_mutex);
            LOG_ERROR(Shell, "SDL_LockTexture failed: {}", SDL_GetError());
            return false;
        }
        for (u32 y = 0; y < frame_height; y++) {
            u8* dst = (u8*)pixels + (iz)y * (iz)pitch;
            u32 const* src = frontend->frame + (iz)y * frame_width;
            mem_copy(dst, src, (iz)frame_width * (iz)sizeof(u32));
        }
        SDL_UnlockTexture(frontend->texture);
        frontend->has_content = true;
    }
    SDL_UnlockMutex(frontend->frame_mutex);

    if (has_frame) {
        // The base image changed or not, the window stays exactly where the
        // user put it; the destination rect below re-fits the picture.
        display_output_size(frame_width, frame_height, &frontend->output_width,
                            &frontend->output_height);
    }

    SDL_SetRenderDrawColor(frontend->renderer, 0, 0, 0, 255);
    SDL_RenderClear(frontend->renderer);
    if (frontend->has_content) {
        SDL_FRect src_rect{0.0f, 0.0f, (float)frontend->frame_width, (float)frontend->frame_height};
        int out_width = 0;
        int out_height = 0;
        bool const have_output = SDL_GetRenderOutputSize(frontend->renderer, &out_width,
                                                         &out_height) &&
                                 out_width > 0 && out_height > 0;
        if (have_output && frontend->output_width > 0 && frontend->output_height > 0) {
            // Fit the picture into the window the user sized: the largest
            // whole multiple of the base image that fits, centered, or a
            // fractional fit when the window is smaller than one multiple.
            u32 const base_width = frontend->output_width;
            u32 const base_height = frontend->output_height;
            u32 const fit_x = (u32)out_width / base_width;
            u32 const fit_y = (u32)out_height / base_height;
            u32 const scale = fit_x < fit_y ? fit_x : fit_y;
            u32 dest_width = 0;
            u32 dest_height = 0;
            if (scale >= 1) {
                dest_width = base_width * scale;
                dest_height = base_height * scale;
            } else {
                f32 const fit_w = (f32)out_width / (f32)base_width;
                f32 const fit_h = (f32)out_height / (f32)base_height;
                f32 const fit = fit_w < fit_h ? fit_w : fit_h;
                dest_width = (u32)((f32)base_width * fit);
                dest_height = (u32)((f32)base_height * fit);
                if (dest_width == 0) {
                    dest_width = 1;
                }
                if (dest_height == 0) {
                    dest_height = 1;
                }
                if (dest_width > (u32)out_width) {
                    dest_width = (u32)out_width;
                }
                if (dest_height > (u32)out_height) {
                    dest_height = (u32)out_height;
                }
            }
            SDL_FRect dest_rect{(f32)(((u32)out_width - dest_width) / 2),
                                (f32)(((u32)out_height - dest_height) / 2), (f32)dest_width,
                                (f32)dest_height};
            SDL_RenderTexture(frontend->renderer, frontend->texture, &src_rect, &dest_rect);
        } else {
            SDL_RenderTexture(frontend->renderer, frontend->texture, &src_rect, nullptr);
        }
    }

    if (frontend->imgui) {
        // The shell is laid out in window coordinates, the same space the
        // game pass just rendered into, so no presentation switch is needed.
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        if (frontend->ui_draw) {
            frontend->ui_draw(frontend->ui_ctx);
        }
        ImGui::Render();
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), frontend->renderer);
    }

    SDL_RenderPresent(frontend->renderer);
    frontend->present_dirty = false;
    frontend_stats_tick(frontend);
    return true;
}

void frontend_invalidate(Frontend* frontend) {
    if (frontend) {
        frontend->present_dirty = true;
    }
}

u64 frontend_now_ns() { return (u64)SDL_GetTicksNS(); }

u16 frontend_pad_buttons(Frontend* frontend) {
    CHECK(frontend);

    // While the shell wants the keyboard (a menu open, a path being typed) the
    // pad reads as released, so arrow keys do not also drive the game.
    if (frontend->imgui && ImGui::GetIO().WantCaptureKeyboard) {
        return PAD_BUTTONS_RELEASED;
    }

    // SDL_PumpEvents runs inside frontend_wait, so this is the state from the
    // most recent event pump. The core samples it once per controller poll.
    bool const* keys = SDL_GetKeyboardState(nullptr);
    u16 buttons = PAD_BUTTONS_RELEASED;

    if (keys[SDL_SCANCODE_UP]) {
        buttons &= (u16)~PAD_BUTTON_UP;
    }
    if (keys[SDL_SCANCODE_DOWN]) {
        buttons &= (u16)~PAD_BUTTON_DOWN;
    }
    if (keys[SDL_SCANCODE_LEFT]) {
        buttons &= (u16)~PAD_BUTTON_LEFT;
    }
    if (keys[SDL_SCANCODE_RIGHT]) {
        buttons &= (u16)~PAD_BUTTON_RIGHT;
    }
    if (keys[SDL_SCANCODE_X]) {
        buttons &= (u16)~PAD_BUTTON_CROSS;
    }
    if (keys[SDL_SCANCODE_Z]) {
        buttons &= (u16)~PAD_BUTTON_SQUARE;
    }
    if (keys[SDL_SCANCODE_C]) {
        buttons &= (u16)~PAD_BUTTON_CIRCLE;
    }
    if (keys[SDL_SCANCODE_V]) {
        buttons &= (u16)~PAD_BUTTON_TRIANGLE;
    }
    if (keys[SDL_SCANCODE_RETURN]) {
        buttons &= (u16)~PAD_BUTTON_START;
    }
    if (keys[SDL_SCANCODE_BACKSPACE]) {
        buttons &= (u16)~PAD_BUTTON_SELECT;
    }
    if (keys[SDL_SCANCODE_Q]) {
        buttons &= (u16)~PAD_BUTTON_L1;
    }
    if (keys[SDL_SCANCODE_E]) {
        buttons &= (u16)~PAD_BUTTON_R1;
    }
    if (keys[SDL_SCANCODE_1]) {
        buttons &= (u16)~PAD_BUTTON_L2;
    }
    if (keys[SDL_SCANCODE_3]) {
        buttons &= (u16)~PAD_BUTTON_R2;
    }
    return buttons;
}

void frontend_pace(u64 deadline_ns) {
    u64 now = (u64)SDL_GetTicksNS();
    if (now >= deadline_ns) {
        return;
    }
    SDL_DelayPrecise(deadline_ns - now);
}

bool frontend_start_worker(Frontend* frontend, FrontendWorkerFn fn, void* data) {
    CHECK(frontend);
    CHECK(fn);
    SDL_SetAtomicInt(&frontend->failed, 0);
    SDL_SetAtomicInt(&frontend->running, 1);
    frontend->worker = SDL_CreateThread(fn, "psx-emulation", data);
    if (!frontend->worker) {
        SDL_SetAtomicInt(&frontend->running, 0);
        return false;
    }
    return true;
}

void frontend_stop_worker(Frontend* frontend) {
    if (!frontend) {
        return;
    }
    SDL_SetAtomicInt(&frontend->running, 0);
    if (frontend->worker) {
        SDL_WaitThread(frontend->worker, nullptr);
        frontend->worker = nullptr;
    }
}

bool frontend_running(Frontend* frontend) {
    return frontend && SDL_GetAtomicInt(&frontend->running) != 0;
}

bool frontend_failed(Frontend* frontend) {
    return frontend && SDL_GetAtomicInt(&frontend->failed) != 0;
}

void frontend_fail(Frontend* frontend) {
    if (!frontend) {
        return;
    }
    SDL_SetAtomicInt(&frontend->failed, 1);
    SDL_Event event{};
    event.type = SDL_EVENT_USER;
    SDL_PushEvent(&event);
}
