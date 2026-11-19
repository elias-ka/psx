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
    u32* rgba;
    Gpu const* gpu;
    u32 output_width;
    u32 output_height;
};

// SDL converts from the SPU's 44.1 kHz to whatever the device runs at, so the
// core never needs a resampler.
static constexpr u32 FRONTEND_AUDIO_RATE = 44100;
static constexpr u32 FRONTEND_AUDIO_CHANNELS = 2;

// Roughly four field periods of queued audio (~93 ms). Beyond this the host
// clock has drifted far enough from the audio device clock that latency would
// grow without bound; the queue is trimmed back to about one field.
static constexpr int FRONTEND_AUDIO_MAX_QUEUED = 16 * 1024;
static constexpr int FRONTEND_AUDIO_TARGET_QUEUED = 4 * 1024;
static constexpr int FRONTEND_AUDIO_FRAME_BYTES =
    (int)(FRONTEND_AUDIO_CHANNELS * sizeof(s16));

// Prefills enough silence that the first field cannot underrun the device.
static constexpr u32 FRONTEND_AUDIO_PREFILL_BLOCKS = 4;

// Discards the oldest queued audio instead of resetting the stream. A whole
// stream reset produces a discontinuity in every queued sample at once; a
// single short gap at the queue head is far less audible.
static void frontend_audio_trim(Frontend* frontend, int queued) {
    int discard = queued - FRONTEND_AUDIO_TARGET_QUEUED;
    discard -= discard % FRONTEND_AUDIO_FRAME_BYTES;
    s16 scratch[256 * FRONTEND_AUDIO_CHANNELS];
    while (discard > 0) {
        int chunk = discard < (int)sizeof(scratch) ? discard : (int)sizeof(scratch);
        int got = SDL_GetAudioStreamData(frontend->audio, scratch, chunk);
        if (got <= 0) {
            return;
        }
        discard -= got;
    }
}

static void frontend_audio_push(void* ctx, s16 const* frames, u32 frame_count) {
    Frontend* frontend = (Frontend*)ctx;
    if (!frontend || !frontend->audio) {
        return;
    }
    int queued = SDL_GetAudioStreamQueued(frontend->audio);
    if (queued > FRONTEND_AUDIO_MAX_QUEUED) {
        frontend_audio_trim(frontend, queued);
    }
    SDL_PutAudioStreamData(frontend->audio, frames,
                           (int)(frame_count * FRONTEND_AUDIO_CHANNELS * (u32)sizeof(s16)));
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

    static const s16 silence[SPU_STAGE_FRAMES * FRONTEND_AUDIO_CHANNELS] = {};
    for (u32 i = 0; i < FRONTEND_AUDIO_PREFILL_BLOCKS; i++) {
        SDL_PutAudioStreamData(frontend->audio, silence, (int)sizeof(silence));
    }
    if (!SDL_ResumeAudioStreamDevice(frontend->audio)) {
        std::println(stderr, "SDL_ResumeAudioStreamDevice failed: {}", SDL_GetError());
        SDL_DestroyAudioStream(frontend->audio);
        frontend->audio = nullptr;
        return;
    }

    frontend->sink = sink;
    sink->push = frontend_audio_push;
    sink->ctx = frontend;
}

static void frontend_audio_close(Frontend* frontend) {
    if (frontend->sink) {
        frontend->sink->push = nullptr;
        frontend->sink->ctx = nullptr;
        frontend->sink = nullptr;
    }
    if (frontend->audio) {
        SDL_DestroyAudioStream(frontend->audio);
        frontend->audio = nullptr;
    }
}

// The source is intended for a 4:3 television, so widen narrow displays and
// derive the output height from the resulting width.
static void display_output_size(GpuDisplayArea const& area, u32* width, u32* height) {
    u32 wide = area.height * 4 / 3;
    u32 out_width = area.width > wide ? area.width : wide;
    *width = out_width;
    *height = out_width * 3 / 4;
}

Frontend* frontend_create(Arena* arena, Gpu const* gpu, u32 scale, SpuAudioSink* sink) {
    CHECK(arena);
    CHECK(gpu);

    Frontend* frontend = push_struct(arena, Frontend);
    frontend->gpu = gpu;
    frontend->rgba = push_array(arena, u32, GPU_VRAM_PIXELS);

    GpuDisplayArea area = gpu_display_area(gpu);
    display_output_size(area, &frontend->output_width, &frontend->output_height);

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        std::println(stderr, "SDL_Init failed: {}", SDL_GetError());
        return nullptr;
    }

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

    if (!SDL_CreateWindowAndRenderer("psx2", (int)(frontend->output_width * scale),
                                     (int)(frontend->output_height * scale), SDL_WINDOW_RESIZABLE,
                                     &frontend->window, &frontend->renderer)) {
        std::println(stderr, "SDL_CreateWindowAndRenderer failed: {}", SDL_GetError());
        SDL_Quit();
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
        SDL_DestroyRenderer(frontend->renderer);
        SDL_DestroyWindow(frontend->window);
        SDL_Quit();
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
        SDL_DestroyRenderer(frontend->renderer);
        SDL_DestroyWindow(frontend->window);
        SDL_Quit();
        return nullptr;
    }
    SDL_SetTextureScaleMode(frontend->texture, SDL_SCALEMODE_NEAREST);

    if (sink) {
        frontend_audio_open(frontend, sink);
    }

    return frontend;
}

void frontend_destroy(Frontend* frontend) {
    if (!frontend) {
        return;
    }
    frontend_audio_close(frontend);
    SDL_DestroyTexture(frontend->texture);
    SDL_DestroyRenderer(frontend->renderer);
    SDL_DestroyWindow(frontend->window);
    SDL_Quit();
}

bool frontend_pump(Frontend* frontend) {
    CHECK(frontend);

    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) {
            return false;
        }
    }
    return true;
}

void frontend_present(Frontend* frontend) {
    CHECK(frontend);

    if ((SDL_GetWindowFlags(frontend->window) & SDL_WINDOW_MINIMIZED) != 0) {
        return;
    }

    GpuDisplayArea area = gpu_display_area(frontend->gpu);
    u32 out_width = 0;
    u32 out_height = 0;
    display_output_size(area, &out_width, &out_height);
    if (out_width != frontend->output_width || out_height != frontend->output_height) {
        frontend->output_width = out_width;
        frontend->output_height = out_height;
        // The base image changed. Keep the integer factor and the letterbox in
        // step and leave the window exactly where the user put it.
        (void)SDL_SetRenderLogicalPresentation(frontend->renderer, (int)out_width,
                                               (int)out_height,
                                               SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
        SDL_SetWindowMinimumSize(frontend->window, (int)out_width, (int)out_height);
    }

    // Convert only the active rectangle so horizontally wrapping displays form
    // a contiguous image. PS1 display pixels are either RGB555 or three-byte
    // 24bpp, selected by GP1(08). ps1_docs/gpu/video-memory-vram.md
    for (u32 y = 0; y < area.height; y++) {
        gpu_display_row(frontend->gpu, area, y, frontend->rgba + (iz)y * area.width);
    }

    SDL_Rect lock_rect{0, 0, (int)area.width, (int)area.height};
    void* pixels = nullptr;
    int pitch = 0;
    if (!SDL_LockTexture(frontend->texture, &lock_rect, &pixels, &pitch)) {
        std::println(stderr, "SDL_LockTexture failed: {}", SDL_GetError());
        return;
    }
    for (u32 y = 0; y < area.height; y++) {
        u8* dst = (u8*)pixels + (iz)y * (iz)pitch;
        u32 const* src = frontend->rgba + (iz)y * area.width;
        mem_copy(dst, src, (iz)area.width * (iz)sizeof(u32));
    }
    SDL_UnlockTexture(frontend->texture);

    SDL_FRect src_rect{0.0f, 0.0f, (float)area.width, (float)area.height};
    SDL_SetRenderDrawColor(frontend->renderer, 0, 0, 0, 255);
    SDL_RenderClear(frontend->renderer);
    SDL_RenderTexture(frontend->renderer, frontend->texture, &src_rect, nullptr);
    SDL_RenderPresent(frontend->renderer);
}

u64 frontend_now_ns() { return (u64)SDL_GetTicksNS(); }

u16 frontend_pad_buttons(Frontend* frontend) {
    CHECK(frontend);

    // SDL_PumpEvents runs inside frontend_pump, so this is the state from the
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
