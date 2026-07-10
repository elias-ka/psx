#include <SDL3/SDL.h>
#include <spdlog/common.h>
#include <spdlog/spdlog.h>

#include <cstdlib>
#include <cstring>
#include <span>

#include "common/filesystem.hpp"
#include "core/bios.hpp"
#include "core/gpu/color.hpp"
#include "core/gpu/gpu.hpp"
#include "core/system.hpp"

namespace Core {
namespace {
void RenderVram(const Gpu::Gpu& gpu, std::span<Gpu::Rgba> output_frame_buffer) {
    const auto& vram = gpu.Vram();

    for (size_t y = 0; y < Gpu::VRAM_HEIGHT; ++y) {
        for (size_t x = 0; x < Gpu::VRAM_WIDTH; ++x) {
            const size_t pixel_index = (Gpu::VRAM_WIDTH * y) + x;
            const auto pixel = Gpu::PsxColor(vram[pixel_index]);
            output_frame_buffer[pixel_index].bits = pixel.ToRgb().bits;
        }
    }
}

int PsxMain(int argc, const char** argv) {
    const std::span<const char*> args{argv, static_cast<size_t>(argc)};
    if (args.size() < 2) {
        fmt::println("Usage: {} <BIOS PATH> [--sideload <EXE PATH>]", args[0]);
        return EXIT_FAILURE;
    }

    const auto bios = Core::Bios::CreateFromFile(args[1]);
    if (!bios) {
        fmt::println("Could not load BIOS");
        return EXIT_FAILURE;
    }

    spdlog::set_level(spdlog::level::debug);
    spdlog::set_pattern("[%^%l%$] %v");

    Core::System system{*bios};
    auto& gpu = system.Gpu();

    if (args.size() == 4 && std::string_view(args[2]) == "--sideload") {
        const auto exe_path = std::filesystem::path(args[3]);
        spdlog::info("Sideloading {} ...", exe_path.filename().string());
        const auto exe = Common::Fs::ReadBinaryFile(exe_path);
        if (!exe) {
            return EXIT_FAILURE;
        }
        system.SideloadExe(*exe);
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        spdlog::error("SDL_Init failed: {}", SDL_GetError());
        return EXIT_FAILURE;
    }

    SDL_Window* window{};
    SDL_Renderer* renderer{};
    if (!SDL_CreateWindowAndRenderer("psx", 1024, 512, 0, &window, &renderer)) {
        spdlog::error("SDL_CreateWindowAndRenderer failed: {}", SDL_GetError());
        return EXIT_FAILURE;
    }
    SDL_SetRenderVSync(renderer, 1);

    static_assert(sizeof(Gpu::Rgba) == 4);
    SDL_Texture* screen_tex =
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, 1024, 512);
    if (screen_tex == nullptr) {
        spdlog::error("SDL_CreateTexture failed: {}", SDL_GetError());
        return EXIT_FAILURE;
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

        std::vector<Gpu::Rgba> display_buffer(1024ULL * 512);
        RenderVram(gpu, display_buffer);

        void* pixels{};
        int pitch{};
        if (!SDL_LockTexture(screen_tex, nullptr, &pixels, &pitch)) {
            spdlog::error("SDL_LockTexture failed: {}", SDL_GetError());
            return EXIT_FAILURE;
        }
        auto* pixel_data = static_cast<u8*>(pixels);
        std::memcpy(pixel_data, display_buffer.data(), display_buffer.size() * sizeof(Gpu::Rgba));
        SDL_UnlockTexture(screen_tex);

        const SDL_FRect scaled_rect = {.x = 0, .y = 0, .w = 1024 * 2, .h = 512 * 2};
        if (!SDL_RenderTexture(renderer, screen_tex, nullptr, &scaled_rect)) {
            spdlog::error("SDL_RenderTexture failed: {}", SDL_GetError());
            return EXIT_FAILURE;
        }

        if (!SDL_RenderPresent(renderer)) {
            spdlog::error("SDL_RenderPresent failed: {}", SDL_GetError());
            return EXIT_FAILURE;
        }
    }

    SDL_DestroyTexture(screen_tex);
    SDL_DestroyWindow(window);
    SDL_DestroyRenderer(renderer);
    SDL_Quit();

    return EXIT_SUCCESS;
}
} // namespace
} // namespace Core

int main(int argc, const char** argv) { return Core::PsxMain(argc, argv); }
