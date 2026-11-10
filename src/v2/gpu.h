#pragma once

#include "base.h"

inline constexpr u32 GPU_VRAM_WIDTH = 1024;
inline constexpr u32 GPU_VRAM_HEIGHT = 512;
inline constexpr iz GPU_VRAM_PIXELS = (iz)GPU_VRAM_WIDTH * GPU_VRAM_HEIGHT;

enum class GpuResult : u8 {
    Unknown,
    Pass,
    Fail,
};

struct Gpu {
    u16* vram;
    u32 status;

    u32 gp0_command;
    u32 gp0_params[3];
    iz gp0_param_count;
    iz gp0_param_needed;

    bool copy_active;
    u32 copy_x;
    u32 copy_y;
    u32 copy_w;
    u32 copy_h;
    u32 copy_pixels;
    u32 copy_index;

    u32 draw_mode;
    u32 draw_area_left;
    u32 draw_area_top;
    u32 draw_area_right;
    u32 draw_area_bottom;
    u32 draw_offset_x;
    u32 draw_offset_y;
};

void gpu_init(Gpu* gpu, u16* vram);
void gpu_reset(Gpu* gpu);
u32 gpu_read(Gpu* gpu, u32 offset, u32 width);
void gpu_write(Gpu* gpu, u32 offset, u32 value, u32 width);
GpuResult gpu_scan_peterlemon(Gpu* gpu);
