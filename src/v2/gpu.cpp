#include "gpu.h"

static void vram_put(Gpu* gpu, u32 x, u32 y, u16 color) {
    if (x < GPU_VRAM_WIDTH && y < GPU_VRAM_HEIGHT) {
        gpu->vram[(iz)y * GPU_VRAM_WIDTH + x] = color;
    }
}

static void fill_rect(Gpu* gpu, u32 x, u32 y, u32 w, u32 h, u16 color) {
    for (u32 yy = 0; yy < h; yy++) {
        for (u32 xx = 0; xx < w; xx++) {
            vram_put(gpu, x + xx, y + yy, color);
        }
    }
}

static void copy_word(Gpu* gpu, u32 word) {
    if (!gpu->copy_active) {
        return;
    }
    if (gpu->copy_w == 0 || gpu->copy_h == 0) {
        gpu->copy_active = false;
        return;
    }

    for (u32 i = 0; i < 2 && gpu->copy_index < gpu->copy_pixels; i++) {
        u32 px = gpu->copy_x + (gpu->copy_index % gpu->copy_w);
        u32 py = gpu->copy_y + (gpu->copy_index / gpu->copy_w);
        u16 color = (u16)(i == 0 ? word : (word >> 16));
        vram_put(gpu, px, py, color);
        gpu->copy_index++;
    }

    if (gpu->copy_index >= gpu->copy_pixels) {
        gpu->copy_active = false;
    }
}

static void gp0_finalize(Gpu* gpu) {
    switch (gpu->gp0_command) {
    case 0x02: {
        u16 color = (u16)gpu->gp0_params[0];
        u32 xy = gpu->gp0_params[1];
        u32 wh = gpu->gp0_params[2];
        fill_rect(gpu, xy & 0xFFFF, xy >> 16, wh & 0xFFFF, wh >> 16, color);
        break;
    }
    case 0xA0: {
        u32 xy = gpu->gp0_params[0];
        u32 wh = gpu->gp0_params[1];
        gpu->copy_x = xy & 0xFFFF;
        gpu->copy_y = xy >> 16;
        gpu->copy_w = wh & 0xFFFF;
        gpu->copy_h = wh >> 16;
        gpu->copy_pixels = gpu->copy_w * gpu->copy_h;
        gpu->copy_index = 0;
        gpu->copy_active = gpu->copy_pixels != 0;
        break;
    }
    case 0xE1:
        gpu->draw_mode = gpu->gp0_params[0];
        break;
    case 0xE3:
        gpu->draw_area_left = gpu->gp0_params[0] & 0x3FF;
        gpu->draw_area_top = (gpu->gp0_params[0] >> 10) & 0x1FF;
        break;
    case 0xE4:
        gpu->draw_area_right = gpu->gp0_params[0] & 0x3FF;
        gpu->draw_area_bottom = (gpu->gp0_params[0] >> 10) & 0x1FF;
        break;
    case 0xE5:
        gpu->draw_offset_x = gpu->gp0_params[0] & 0x7FF;
        gpu->draw_offset_y = (gpu->gp0_params[0] >> 11) & 0x7FF;
        break;
    default:
        break;
    }
}

static void gp0_start(Gpu* gpu, u32 word) {
    u32 opcode = word >> 24;
    gpu->gp0_command = opcode;
    gpu->gp0_param_count = 0;
    gpu->gp0_param_needed = 0;

    switch (opcode) {
    case 0x02:
        // Fill rectangle carries its color in the command word.
        gpu->gp0_params[0] = word & 0xFFFFFF;
        gpu->gp0_param_count = 1;
        gpu->gp0_param_needed = 3;
        break;
    case 0xA0:
        gpu->gp0_param_needed = 2;
        break;
    case 0xE1:
    case 0xE3:
    case 0xE4:
    case 0xE5:
        // Draw-mode commands carry their parameter in the command word.
        gpu->gp0_params[0] = word & 0xFFFFFF;
        gpu->gp0_param_count = 1;
        gpu->gp0_param_needed = 1;
        gp0_finalize(gpu);
        gpu->gp0_param_needed = 0;
        break;
    default:
        break;
    }
}

static void gp0_write(Gpu* gpu, u32 word) {
    if (gpu->copy_active) {
        copy_word(gpu, word);
        return;
    }

    if (gpu->gp0_param_needed == 0) {
        gp0_start(gpu, word);
        return;
    }

    if (gpu->gp0_param_count < (iz)countof(gpu->gp0_params)) {
        gpu->gp0_params[gpu->gp0_param_count++] = word;
    }

    if (gpu->gp0_param_count == gpu->gp0_param_needed) {
        gp0_finalize(gpu);
        gpu->gp0_param_needed = 0;
    }
}

void gpu_init(Gpu* gpu, u16* vram) {
    CHECK(gpu);
    CHECK(vram);
    mem_zero(gpu, (iz)sizeof(*gpu));
    gpu->vram = vram;
    gpu_reset(gpu);
}

void gpu_reset(Gpu* gpu) {
    CHECK(gpu);
    u16* vram = gpu->vram;
    mem_zero(vram, GPU_VRAM_PIXELS * (iz)sizeof(u16));
    mem_zero(gpu, (iz)sizeof(*gpu));
    gpu->vram = vram;
    gpu->status = 0x14802000;
}

u32 gpu_read(Gpu* gpu, u32 offset, u32 width) {
    if (offset == 4 || offset == 6) {
        u32 shift = (offset & 3) * 8;
        u32 mask = width == 1 ? 0xFFu : (width == 2 ? 0xFFFFu : 0xFFFFFFFFu);
        return (gpu->status >> shift) & mask;
    }
    return 0;
}

void gpu_write(Gpu* gpu, u32 offset, u32 value, u32 width) {
    (void)width;
    if (offset == 0) {
        gp0_write(gpu, value);
    }
    // GP1 commands do not affect the minimal renderer.
}

GpuResult gpu_scan_peterlemon(Gpu* gpu) {
    bool saw_green = false;
    bool saw_red = false;

    // PeterLemon's CPUTest template draws PASS/FAIL at x=280, below the header.
    for (u32 y = 16; y < GPU_VRAM_HEIGHT; y++) {
        for (u32 x = 280; x < 320; x++) {
            u16 pixel = gpu->vram[(iz)y * GPU_VRAM_WIDTH + x];
            u32 red = pixel & 0x1F;
            u32 green = (pixel >> 5) & 0x1F;
            if (red != 0 && green == 0) {
                saw_red = true;
            }
            if (green != 0 && red == 0) {
                saw_green = true;
            }
        }
    }

    if (saw_red) {
        return GpuResult::Fail;
    }
    if (saw_green) {
        return GpuResult::Pass;
    }
    return GpuResult::Unknown;
}
