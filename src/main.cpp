#include <SDL3/SDL.h>
#include <SDL3/SDL_surface.h>
#include <SDL3/SDL_video.h>
#include <spdlog/spdlog.h>

#include <cstddef>

#include "common/filesystem.hpp"
#include "core/bios.hpp"
#include "core/gpu.hpp"
#include "core/mips/interpreter.hpp"
#include "core/system.hpp"

namespace {
u8 Convert5BitTo8Bit(u16 color) {
    return static_cast<u8>(std::round((color * 255.0) / 31.0));
}

void RenderVRAM(Core::GPU::GPU& gpu, std::span<u16> display_buffer) {
    const auto& vram = gpu.GetVRAM();
    const auto [width, height] = gpu.GetDisplayResolution();
    const auto [x1, y1] = gpu.GetDisplayStart();

    for (size_t y = y1; y < y1 + height; ++y) {
        for (size_t x = 0; x1 < x1 + width; ++x) {
            const auto index = (y * 1024) + x;
            const u16 pixel = vram[index];
            const auto r = Convert5BitTo8Bit(pixel & 0x1F);
            const auto g = Convert5BitTo8Bit((pixel >> 5) & 0x1F);
            const auto b = Convert5BitTo8Bit((pixel >> 10) & 0x1F);

            display_buffer[index] = static_cast<u16>((b << 10) | (g << 5) | r);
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
    if (!SDL_CreateWindowAndRenderer("psx", 320, 240, 0, &window, &renderer)) {
        spdlog::error("SDL_CreateWindowAndRenderer failed: {}", SDL_GetError());
        return 1;
    }
    SDL_SetWindowMinimumSize(window, 320, 240);
    SDL_SetRenderVSync(renderer, 1);

    SDL_Texture* screen_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XBGR1555,
                                                SDL_TEXTUREACCESS_STREAMING, 1024, 512);
    if (screen_tex == nullptr) {
        spdlog::error("SDL_CreateTexture failed: {}", SDL_GetError());
        return 1;
    }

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

        system.RunFrame();

        SDL_SetRenderDrawColor(renderer, 0x00, 0x00, 0x00, 0xFF);
        SDL_RenderClear(renderer);

        std::vector<u16> display_buffer(1024ULL * 512);
        RenderVRAM(system.GetGPU(), display_buffer);
        SDL_UpdateTexture(screen_tex, nullptr, display_buffer.data(),
                          1024 * sizeof(display_buffer[0]));
        SDL_RenderTexture(renderer, screen_tex, nullptr, nullptr);

        SDL_RenderPresent(renderer);
    }

    SDL_DestroyTexture(screen_tex);
    SDL_DestroyWindow(window);
    SDL_DestroyRenderer(renderer);
    SDL_Quit();
}
