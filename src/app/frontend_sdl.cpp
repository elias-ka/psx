#include "frontend_sdl.h"

#include "gpu.h"
#include "pad.h"

#include <SDL3/SDL.h>

#include <print>

struct Frontend {
    SDL_Window* window;
    SDL_Renderer* renderer;
    SDL_Texture* texture;
    SDL_AudioStream* audio;
    SpuAudioSink* sink;
    u32* rgba; // worker-private conversion buffer
    Gpu const* gpu;
    u32 output_width;
    u32 output_height;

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

static void frontend_audio_open(Frontend* frontend, SpuAudioSink* sink) {
    SDL_AudioSpec spec{};
    spec.format = SDL_AUDIO_S16;
    spec.channels = FRONTEND_AUDIO_CHANNELS;
    spec.freq = (int)FRONTEND_AUDIO_RATE;

    frontend->audio =
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!frontend->audio) {
        std::println(stderr, "SDL_OpenAudioDeviceStream failed: {}", SDL_GetError());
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
        std::println(stderr, "SDL_ResumeAudioStreamDevice failed: {}", SDL_GetError());
        SDL_DestroyAudioStream(frontend->audio);
        frontend->audio = nullptr;
        return;
    }

    frontend->audio_driver = SDL_GetCurrentAudioDriver();
    SDL_AudioSpec device_spec{};
    frontend->audio_device_rate = SDL_GetAudioStreamFormat(frontend->audio, nullptr, &device_spec)
                                      ? (int)device_spec.freq
                                      : 0;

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
        std::println("audio: frames={} depth={}..{} target={} empty_pushes={} trims={} "
                     "trimmed_frames={} requests={} requested_frames={} driver={} device_rate={}",
                     frontend->audio_frames, minimum, frontend->audio_max_queued,
                     FRONTEND_AUDIO_TARGET_FRAMES, frontend->audio_empty_pushes,
                     frontend->audio_trims, frontend->audio_trimmed_frames,
                     frontend->audio_requests, frontend->audio_requested_frames,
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

Frontend* frontend_create(Arena* arena, Gpu const* gpu, u32 scale, Str title, SpuAudioSink* sink) {
    CHECK(arena);
    CHECK(gpu);

    Str window_title =
        title.len > 0 ? str_concat(arena, str_from_cstr("psx | "), title) : str_from_cstr("psx");
    char* window_title_c = str_to_cstr(arena, window_title);

    Frontend* frontend = push_struct(arena, Frontend);
    frontend->gpu = gpu;
    frontend->base_title = window_title;
    SDL_SetAtomicInt(&frontend->stats_frames, 0);
    frontend->rgba = push_array(arena, u32, GPU_VRAM_PIXELS);
    frontend->frame = push_array(arena, u32, GPU_VRAM_PIXELS);
    SDL_SetAtomicInt(&frontend->pad_buttons, (int)PAD_BUTTONS_RELEASED);

    GpuDisplayArea area = gpu_display_area(gpu);
    display_output_size(area.width, area.height, &frontend->output_width, &frontend->output_height);

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        std::println(stderr, "SDL_Init failed: {}", SDL_GetError());
        return nullptr;
    }
    bool keep = false;
    DEFER({
        if (!keep)
            frontend_destroy(frontend);
    });

    // Fit the window to the usable desktop: scale 0 (the default) means the
    // largest whole multiple that fits, and an explicit scale is reduced when it
    // would overflow.
    u32 fit = 1;
    SDL_Rect bounds{};
    if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &bounds)) {
        u32 fit_x = (u32)bounds.w / frontend->output_width;
        u32 fit_y = (u32)bounds.h / frontend->output_height;
        fit = fit_x < fit_y ? fit_x : fit_y;
        if (fit == 0) {
            fit = 1;
        }
    }
    if (scale == 0 || scale > fit) {
        scale = fit;
    }

    if (!SDL_CreateWindowAndRenderer(window_title_c, (int)(frontend->output_width * scale),
                                     (int)(frontend->output_height * scale), SDL_WINDOW_RESIZABLE,
                                     &frontend->window, &frontend->renderer)) {
        std::println(stderr, "SDL_CreateWindowAndRenderer failed: {}", SDL_GetError());
        return nullptr;
    }

    (void)SDL_SetRenderVSync(frontend->renderer, 1);

    // Present at whole-number multiples of the base image and letterbox the
    // rest. SDL recomputes the factor on every resize, so the picture is never
    // resampled by a fractional amount.
    if (!SDL_SetRenderLogicalPresentation(frontend->renderer, (int)frontend->output_width,
                                          (int)frontend->output_height,
                                          SDL_LOGICAL_PRESENTATION_INTEGER_SCALE)) {
        std::println(stderr, "SDL_SetRenderLogicalPresentation failed: {}", SDL_GetError());
        return nullptr;
    }
    // Below one whole multiple there is no integer factor, so the window floor
    // is the base image itself.
    SDL_SetWindowMinimumSize(frontend->window, (int)frontend->output_width,
                             (int)frontend->output_height);

    frontend->texture =
        SDL_CreateTexture(frontend->renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                          GPU_VRAM_WIDTH, GPU_VRAM_HEIGHT);
    if (!frontend->texture) {
        std::println(stderr, "SDL_CreateTexture failed: {}", SDL_GetError());
        return nullptr;
    }
    SDL_SetTextureScaleMode(frontend->texture, SDL_SCALEMODE_NEAREST);

    frontend->frame_mutex = SDL_CreateMutex();
    if (!frontend->frame_mutex) {
        std::println(stderr, "SDL_CreateMutex failed: {}", SDL_GetError());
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
    if (SDL_WaitEventTimeout(&event, 100)) {
        for (;;) {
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

    SDL_SetAtomicInt(&frontend->pad_buttons, (int)frontend_pad_buttons(frontend));
    return true;
}

u16 frontend_pad_state(Frontend* frontend) {
    if (!frontend) {
        return PAD_BUTTONS_RELEASED;
    }
    return (u16)SDL_GetAtomicInt(&frontend->pad_buttons);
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

    SDL_LockMutex(frontend->frame_mutex);
    if (!SDL_GetAtomicInt(&frontend->has_frame)) {
        SDL_UnlockMutex(frontend->frame_mutex);
        return false;
    }
    // Clear before the upload so a frame published while this one is being
    // copied is not lost.
    SDL_SetAtomicInt(&frontend->has_frame, 0);

    u32 frame_width = frontend->frame_width;
    u32 frame_height = frontend->frame_height;
    SDL_Rect lock_rect{0, 0, (int)frame_width, (int)frame_height};
    void* pixels = nullptr;
    int pitch = 0;
    bool uploaded = SDL_LockTexture(frontend->texture, &lock_rect, &pixels, &pitch);
    if (uploaded) {
        for (u32 y = 0; y < frame_height; y++) {
            u8* dst = (u8*)pixels + (iz)y * (iz)pitch;
            u32 const* src = frontend->frame + (iz)y * frame_width;
            mem_copy(dst, src, (iz)frame_width * (iz)sizeof(u32));
        }
        SDL_UnlockTexture(frontend->texture);
    }
    SDL_UnlockMutex(frontend->frame_mutex);

    if (!uploaded) {
        std::println(stderr, "SDL_LockTexture failed: {}", SDL_GetError());
        return false;
    }

    u32 out_width = 0;
    u32 out_height = 0;
    display_output_size(frame_width, frame_height, &out_width, &out_height);
    if (out_width != frontend->output_width || out_height != frontend->output_height) {
        frontend->output_width = out_width;
        frontend->output_height = out_height;
        // The base image changed. Keep the integer factor and the letterbox in
        // step and leave the window exactly where the user put it.
        (void)SDL_SetRenderLogicalPresentation(frontend->renderer, (int)out_width, (int)out_height,
                                               SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
        SDL_SetWindowMinimumSize(frontend->window, (int)out_width, (int)out_height);
    }

    SDL_FRect src_rect{0.0f, 0.0f, (float)frame_width, (float)frame_height};
    SDL_SetRenderDrawColor(frontend->renderer, 0, 0, 0, 255);
    SDL_RenderClear(frontend->renderer);
    SDL_RenderTexture(frontend->renderer, frontend->texture, &src_rect, nullptr);
    SDL_RenderPresent(frontend->renderer);
    frontend_stats_tick(frontend);
    return true;
}

u64 frontend_now_ns() { return (u64)SDL_GetTicksNS(); }

u16 frontend_pad_buttons(Frontend* frontend) {
    CHECK(frontend);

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
