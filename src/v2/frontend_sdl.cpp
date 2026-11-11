#include "frontend_sdl.h"

#include "gpu.h"

#include <SDL3/SDL.h>

#include <print>

struct Frontend {
    SDL_Window* window;
    SDL_Renderer* renderer;
    SDL_Texture* texture;
    u32* rgba;
    u16 const* vram;
};

static u32 expand5(u32 value) { return (value << 3) | (value >> 2); }

Frontend* frontend_create(Arena* arena, u16 const* vram, u32 scale) {
    CHECK(arena);
    CHECK(vram);

    Frontend* frontend = push_struct(arena, Frontend);
    frontend->vram = vram;
    frontend->rgba = push_array(arena, u32, GPU_VRAM_PIXELS);

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::println(stderr, "SDL_Init failed: {}", SDL_GetError());
        return nullptr;
    }

    // Shrink the scale so the window fits the usable desktop.
    SDL_Rect bounds{};
    if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &bounds)) {
        u32 fit_x = (u32)bounds.w / GPU_VRAM_WIDTH;
        u32 fit_y = (u32)bounds.h / GPU_VRAM_HEIGHT;
        u32 fit = fit_x < fit_y ? fit_x : fit_y;
        if (fit == 0) {
            fit = 1;
        }
        if (scale > fit) {
            scale = fit;
        }
    }

    if (!SDL_CreateWindowAndRenderer("psx2", (int)(GPU_VRAM_WIDTH * scale),
                                     (int)(GPU_VRAM_HEIGHT * scale), SDL_WINDOW_RESIZABLE,
                                     &frontend->window, &frontend->renderer)) {
        std::println(stderr, "SDL_CreateWindowAndRenderer failed: {}", SDL_GetError());
        SDL_Quit();
        return nullptr;
    }

    (void)SDL_SetRenderVSync(frontend->renderer, 1);

    frontend->texture =
        SDL_CreateTexture(frontend->renderer, SDL_PIXELFORMAT_ARGB8888,
                          SDL_TEXTUREACCESS_STREAMING, GPU_VRAM_WIDTH, GPU_VRAM_HEIGHT);
    if (!frontend->texture) {
        std::println(stderr, "SDL_CreateTexture failed: {}", SDL_GetError());
        SDL_DestroyRenderer(frontend->renderer);
        SDL_DestroyWindow(frontend->window);
        SDL_Quit();
        return nullptr;
    }
    SDL_SetTextureScaleMode(frontend->texture, SDL_SCALEMODE_NEAREST);

    return frontend;
}

void frontend_destroy(Frontend* frontend) {
    if (!frontend) {
        return;
    }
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

    // PS1 VRAM is 5:5:5:1; bit 15 is the mask/semi-transparency flag, not alpha.
    // ps1_docs/gpu/video-memory-vram.md
    for (iz i = 0; i < GPU_VRAM_PIXELS; i++) {
        u16 color = frontend->vram[i];
        u32 red = expand5((u32)(color & 0x1F));
        u32 green = expand5((u32)((color >> 5) & 0x1F));
        u32 blue = expand5((u32)((color >> 10) & 0x1F));
        frontend->rgba[i] = 0xFF000000u | (red << 16) | (green << 8) | blue;
    }

    void* pixels = nullptr;
    int pitch = 0;
    if (!SDL_LockTexture(frontend->texture, nullptr, &pixels, &pitch)) {
        std::println(stderr, "SDL_LockTexture failed: {}", SDL_GetError());
        return;
    }
    for (u32 y = 0; y < GPU_VRAM_HEIGHT; y++) {
        u8* dst = (u8*)pixels + (iz)y * (iz)pitch;
        u32 const* src = frontend->rgba + (iz)y * GPU_VRAM_WIDTH;
        mem_copy(dst, src, (iz)GPU_VRAM_WIDTH * (iz)sizeof(u32));
    }
    SDL_UnlockTexture(frontend->texture);

    SDL_SetRenderDrawColor(frontend->renderer, 0, 0, 0, 255);
    SDL_RenderClear(frontend->renderer);
    SDL_RenderTexture(frontend->renderer, frontend->texture, nullptr, nullptr);
    SDL_RenderPresent(frontend->renderer);
}
