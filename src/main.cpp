#include <SDL3/SDL.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_video.h>
#include <spdlog/spdlog.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb/stb_image_write.h>

#include <cstddef>

#include "common/filesystem.hpp"
#include "core/bios.hpp"
#include "core/gpu.hpp"
#include "core/mips/interpreter.hpp"
#include "core/system.hpp"

namespace {
using Color = Core::GPU::Color;

void RenderVRAM(const Core::GPU::GPU& gpu, std::span<Color> output_frame_buffer) {
    const auto& vram = gpu.GetVRAM();

    for (size_t y = 0; y < Core::GPU::VRAM_HEIGHT; ++y) {
        for (size_t x = 0; x < Core::GPU::VRAM_WIDTH; ++x) {
            const size_t pixel_index = (Core::GPU::VRAM_WIDTH * y) + x;
            const u16 pixel = vram[pixel_index];

            const u8 r = Color::Convert5BitTo8Bit(pixel & 0x1F);
            const u8 g = Color::Convert5BitTo8Bit((pixel >> 5) & 0x1F);
            const u8 b = Color::Convert5BitTo8Bit((pixel >> 10) & 0x1F);

            output_frame_buffer[pixel_index] = Color{.r = r, .g = g, .b = b};
        }
    }
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc < 2) {
        fmt::println("Usage: {} <BIOS PATH> [--sideload <EXE PATH>]", argv[0]);
        return 1;
    }

    const auto bios = Core::BIOS::FromFile(argv[1]);
    if (!bios) {
        fmt::println("Could not load BIOS");
        return 1;
    }

    spdlog::set_level(spdlog::level::debug);

    Core::System system{*bios};
    auto& gpu = system.GetGPU();

    if (argc == 4 && std::string_view(argv[2]) == "--sideload") {
        const auto exe_path = std::filesystem::path(argv[3]);
        spdlog::info("Sideloading {} ...", exe_path.filename().string());
        const auto exe = Common::FS::ReadBinaryFile(exe_path);
        if (!exe) {
            return 1;
        }
        system.SideloadEXE(*exe);
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        spdlog::error("SDL_Init failed: {}", SDL_GetError());
        return 1;
    }

    SDL_Window* window{};
    SDL_Renderer* renderer{};
    if (!SDL_CreateWindowAndRenderer("psx", 1024, 512, 0, &window, &renderer)) {
        spdlog::error("SDL_CreateWindowAndRenderer failed: {}", SDL_GetError());
        return 1;
    }
    SDL_SetRenderVSync(renderer, 1);

    SDL_Texture* screen_tex =
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, 1024, 512);
    if (screen_tex == nullptr) {
        spdlog::error("SDL_CreateTexture failed: {}", SDL_GetError());
        return 1;
    }
    SDL_SetTextureScaleMode(screen_tex, SDL_SCALEMODE_NEAREST);

    bool run = true;

    while (run) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_EVENT_QUIT:
                run = false;
                break;
            default:
                break;
            }
        }

        if ((SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) != 0U) {
            SDL_Delay(10);
            continue;
        }

        SDL_SetRenderDrawColor(renderer, 0x00, 0x00, 0x00, 0xFF);
        SDL_RenderClear(renderer);

        system.RunFrame();

        std::vector<Color> display_buffer(1024ULL * 512);
        RenderVRAM(gpu, display_buffer);

        void* pixels = nullptr;
        int pitch = 0;
        if (!SDL_LockTexture(screen_tex, nullptr, &pixels, &pitch)) {
            spdlog::error("SDL_LockTexture failed: {}", SDL_GetError());
            return 1;
        }

        u8* pixel_data = reinterpret_cast<u8*>(pixels);
        for (u32 y = 0; y < 512; ++y) {
            for (u32 x = 0; x < 1024; ++x) {
                const Color& color = display_buffer[(y * 1024) + x];
                const size_t offset = static_cast<size_t>(y * pitch) + (x * sizeof(color));
                pixel_data[offset] = color.r;
                pixel_data[offset + 1] = color.g;
                pixel_data[offset + 2] = color.b;
            }
        }

        SDL_UnlockTexture(screen_tex);

        const SDL_FRect dst_rect = {0, 0, 1024 * 2, 512 * 2};

        if (!SDL_RenderTexture(renderer, screen_tex, nullptr, &dst_rect)) {
            spdlog::error("SDL_RenderTexture failed: {}", SDL_GetError());
            return 1;
        }

        if (!SDL_RenderPresent(renderer)) {
            spdlog::error("SDL_RenderPresent failed: {}", SDL_GetError());
            return 1;
        }
    }

    SDL_DestroyTexture(screen_tex);
    SDL_DestroyWindow(window);
    SDL_DestroyRenderer(renderer);
    SDL_Quit();
}
