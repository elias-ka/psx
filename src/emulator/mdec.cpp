#include "mdec.h"

namespace {

// Zagzig scan order: maps a zigzag coefficient index to its raster index.
// ps1_docs/cpu/mdec/macroblockdecodermdec.md, "zagzig".
constexpr u8 ZAGZIG[64] = {
    0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48,
    41, 34, 27, 20, 13, 6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23,
    30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63,
};

s32 sign10(u32 value) { return (s32)(value << 22) >> 22; }

s32 clamp_s32(s32 value, s32 low, s32 high) {
    return value < low ? low : (value > high ? high : value);
}

s32 round_s32(f32 value) { return (s32)(value >= 0.0f ? value + 0.5f : value - 0.5f); }

u16 half_at(Mdec const* mdec, iz index) {
    return (u16)(mdec->input[index >> 1] >> ((index & 1) * 16));
}

u32 mdec_status(Mdec const* mdec) {
    u32 status = 0;
    if (mdec->output_read >= mdec->output_bytes) {
        status |= 1u << 31;
    }
    if (mdec->busy) {
        status |= 1u << 29;
    }
    // Data-in FIFO full, or the command's last word received. The FIFO holds
    // 32 words. ps1_docs/cpu/mdec/macroblockdecodermdec.md, MDEC status.
    if (mdec->busy && (mdec->input_words >= MDEC_INPUT_FIFO_WORDS || mdec->remaining == 0)) {
        status |= 1u << 30;
    }
    if (mdec->control_data_in_enable != 0 && mdec->busy) {
        status |= 1u << 28;
    }
    if (mdec->control_data_out_enable != 0 && mdec->output_read < mdec->output_bytes) {
        status |= 1u << 27;
    }
    status |= (u32)(mdec->depth & 3u) << 25;
    if (mdec->signed_output) {
        status |= 1u << 24;
    }
    if (mdec->bit15) {
        status |= 1u << 23;
    }
    status |= 4u << 16;
    if (mdec->busy) {
        status |= (mdec->remaining - 1u) & 0xFFFFu;
    } else if (!mdec->reset_state) {
        status |= mdec->status_low & 0xFFFFu;
    }
    return status;
}

void idct(s16 const* scale, s16 const* input, s16* output) {
    s32 temp[64];
    // Rows: transform each frequency row v into spatial x.
    for (s32 v = 0; v < 8; v++) {
        for (s32 x = 0; x < 8; x++) {
            s64 sum = 0;
            for (s32 u = 0; u < 8; u++) {
                sum += (s64)input[v * 8 + u] * (s64)scale[u * 8 + x];
            }
            temp[v * 8 + x] = (s32)((sum + 0x8000) / 0x10000);
        }
    }
    // Columns: transform each frequency column v into spatial y.
    for (s32 y = 0; y < 8; y++) {
        for (s32 x = 0; x < 8; x++) {
            s64 sum = 0;
            for (s32 v = 0; v < 8; v++) {
                sum += (s64)temp[v * 8 + x] * (s64)scale[v * 8 + y];
            }
            output[y * 8 + x] = (s16)clamp_s32((s32)((sum + 0x8000) / 0x10000), -0x8000, 0x7FFF);
        }
    }
}

bool rl_decode_block(Mdec const* mdec, iz* cursor, iz half_count, s16* block, u16 const* quant) {
    for (iz i = 0; i < 64; i++) {
        block[i] = 0;
    }

    while (*cursor < half_count && half_at(mdec, *cursor) == 0xFE00) {
        (*cursor)++;
    }
    if (*cursor >= half_count) {
        return false;
    }

    u16 n = half_at(mdec, *cursor);
    (*cursor)++;
    u32 q_scale = (n >> 10) & 0x3Fu;
    iz k = 0;
    s32 value = sign10(n & 0x3FFu) * (s32)quant[0];

    for (;;) {
        if (q_scale == 0) {
            value = sign10(n & 0x3FFu) * 2;
        }
        value = clamp_s32(value, -0x400, 0x3FF);
        if (q_scale > 0) {
            block[ZAGZIG[k]] = (s16)value;
        } else {
            block[k] = (s16)value;
        }

        if (*cursor >= half_count) {
            return false;
        }
        n = half_at(mdec, *cursor);
        (*cursor)++;
        k += (iz)((n >> 10) & 0x3Fu) + 1;
        if (k > 63) {
            break;
        }
        value = (sign10(n & 0x3FFu) * (s32)quant[k] * (s32)q_scale + 4) / 8;
    }
    return true;
}

void compose_macroblock(Mdec* mdec, s16 const blocks[6][64]) {
    if (mdec->depth < 2) {
        return;
    }
    iz bytes_per_pixel = mdec->depth == 2 ? 3 : 2;
    if (mdec->output_bytes + 256 * bytes_per_pixel > MDEC_OUTPUT_BYTES) {
        return;
    }

    for (u32 y = 0; y < 16; y++) {
        for (u32 x = 0; x < 16; x++) {
            iz colour_index = (iz)(x >> 1) + (iz)(y >> 1) * 8;
            s32 cr = blocks[0][colour_index];
            s32 cb = blocks[1][colour_index];
            iz luma_block = (x >> 3) + (y >> 3) * 2;
            s32 luma = blocks[2 + luma_block][(iz)(x & 7) + (iz)(y & 7) * 8];

            f32 r = (f32)luma + 1.402f * (f32)cr;
            f32 g = (f32)luma - 0.3437f * (f32)cb - 0.7143f * (f32)cr;
            f32 b = (f32)luma + 1.7754f * (f32)cb;
            s32 ri = clamp_s32(round_s32(r), -128, 127);
            s32 gi = clamp_s32(round_s32(g), -128, 127);
            s32 bi = clamp_s32(round_s32(b), -128, 127);
            if (!mdec->signed_output) {
                ri += 128;
                gi += 128;
                bi += 128;
            }

            // Output follows the VRAM pixel formats: 24bpp stores R,G,B bytes
            // and 15bpp packs R in bits 0-4. ps1_docs/gpu/video-memory-vram.md
            if (mdec->depth == 2) {
                mdec->output[mdec->output_bytes++] = (u8)ri;
                mdec->output[mdec->output_bytes++] = (u8)gi;
                mdec->output[mdec->output_bytes++] = (u8)bi;
            } else {
                u16 pixel = (u16)(((ri >> 3) & 0x1F) | (((gi >> 3) & 0x1F) << 5) |
                                  (((bi >> 3) & 0x1F) << 10));
                if (mdec->bit15) {
                    pixel |= 0x8000u;
                }
                mdec->output[mdec->output_bytes++] = (u8)(pixel & 0xFFu);
                mdec->output[mdec->output_bytes++] = (u8)(pixel >> 8);
            }
        }
    }
}

void decode_macroblocks(Mdec* mdec) {
    mdec->output_bytes = 0;
    mdec->output_read = 0;
    if (mdec->depth < 2) {
        return;
    }

    iz half_count = mdec->input_words * 2;
    iz cursor = 0;
    while (cursor < half_count) {
        // Trailing FE00 padding is not part of a macroblock.
        iz probe = cursor;
        while (probe < half_count && half_at(mdec, probe) == 0xFE00) {
            probe++;
        }
        if (probe >= half_count) {
            break;
        }
        cursor = probe;

        s16 blocks[6][64];
        bool ok = true;
        for (u32 block = 0; block < 6 && ok; block++) {
            u16 const* quant = block < 2 ? mdec->quant_uv : mdec->quant_y;
            ok = rl_decode_block(mdec, &cursor, half_count, blocks[block], quant);
        }
        if (!ok) {
            break;
        }

        s16 pixels[6][64];
        for (u32 block = 0; block < 6; block++) {
            idct(mdec->scale, blocks[block], pixels[block]);
        }
        compose_macroblock(mdec, pixels);
        if (mdec->output_bytes + 512 > MDEC_OUTPUT_BYTES) {
            break;
        }
    }
}

void load_quant_tables(Mdec* mdec) {
    for (iz i = 0; i < 64; i++) {
        u32 word = mdec->input[i >> 2];
        mdec->quant_y[i] = (u16)((word >> ((i & 3) * 8)) & 0xFFu);
    }
    if ((mdec->command & 1u) != 0) {
        for (iz i = 0; i < 64; i++) {
            u32 word = mdec->input[16 + (i >> 2)];
            mdec->quant_uv[i] = (u16)((word >> ((i & 3) * 8)) & 0xFFu);
        }
    }
}

void load_scale_table(Mdec* mdec) {
    for (iz i = 0; i < 64; i++) {
        mdec->scale[i] = (s16)((mdec->input[i >> 1] >> ((i & 1) * 16)) & 0xFFFFu);
    }
}

void finish_command(Mdec* mdec) {
    u32 command = mdec->command >> 29;
    if (command == 1) {
        decode_macroblocks(mdec);
    } else if (command == 2) {
        load_quant_tables(mdec);
    } else if (command == 3) {
        load_scale_table(mdec);
    }
    mdec->busy = false;
    mdec->reset_state = false;
    mdec->remaining = 0;
    mdec->status_low = 0xFFFF;
    mdec->input_words = 0;
    mdec->input_capacity = 0;
}

} // namespace

void mdec_init(Mdec* mdec, u32* input, u8* output) {
    mem_zero(mdec, (iz)sizeof(*mdec));
    mdec->input = input;
    mdec->output = output;
    mdec_reset(mdec);
}

void mdec_reset(Mdec* mdec) {
    mdec->control = 0;
    mdec->command = 0;
    mdec->remaining = 0;
    mdec->status_low = 0;
    mdec->input_words = 0;
    mdec->input_capacity = 0;
    mdec->output_bytes = 0;
    mdec->output_read = 0;
    mdec->depth = 0;
    mdec->signed_output = false;
    mdec->bit15 = false;
    mdec->busy = false;
    mdec->reset_state = true;
}

u32 mdec_read(Mdec* mdec, u32 offset) {
    DCHECK(mdec);
    if ((offset & 4u) != 0) {
        return mdec_status(mdec);
    }
    if (mdec->output_read + 4 > mdec->output_bytes) {
        mdec->output_read = mdec->output_bytes;
        return 0;
    }
    u32 value = (u32)mdec->output[mdec->output_read] |
                ((u32)mdec->output[mdec->output_read + 1] << 8) |
                ((u32)mdec->output[mdec->output_read + 2] << 16) |
                ((u32)mdec->output[mdec->output_read + 3] << 24);
    mdec->output_read += 4;
    return value;
}

// MDEC0 command word. ps1_docs/cpu/mdec/macroblockdecodermdec.md, MDEC0.
union MdecCommandBits {
    u32 value;
    BitField<0, 16, u32> word_count;
    BitField<25, 1, u32> bit15;
    BitField<26, 1, u32> signed_output;
    BitField<27, 2, u32> depth;
    BitField<29, 3, u32> command;
};

void mdec_write(Mdec* mdec, u32 offset, u32 value) {
    DCHECK(mdec);
    if ((offset & 4u) != 0) {
        if ((value & 0x80000000u) != 0) {
            mdec_reset(mdec);
        } else {
            mdec->control = value & 0x60000000u;
        }
        return;
    }

    if (mdec->busy) {
        iz index = mdec->input_words;
        if (index < mdec->input_capacity && index < (iz)MDEC_INPUT_WORDS) {
            mdec->input[index] = value;
            mdec->input_words = index + 1;
        }
        if (mdec->remaining > 0) {
            mdec->remaining--;
        }
        if (mdec->remaining == 0) {
            finish_command(mdec);
        }
        return;
    }

    mdec->reset_state = false;
    mdec->command = value;
    MdecCommandBits cmd;
    cmd.value = value;
    mdec->depth = (u8)cmd.depth;
    mdec->signed_output = cmd.signed_output != 0;
    mdec->bit15 = cmd.bit15 != 0;
    mdec->output_bytes = 0;
    mdec->output_read = 0;

    u32 command = (u32)cmd.command;
    if (command == 1) {
        mdec->remaining = cmd.word_count;
        mdec->input_capacity = (iz)mdec->remaining;
        mdec->input_words = 0;
        mdec->busy = mdec->remaining > 0;
        if (!mdec->busy) {
            finish_command(mdec);
        }
    } else if (command == 2) {
        mdec->remaining = (cmd.word_count & 1u) != 0 ? 32u : 16u;
        mdec->input_capacity = (iz)mdec->remaining;
        mdec->input_words = 0;
        mdec->busy = true;
    } else if (command == 3) {
        mdec->remaining = 32;
        mdec->input_capacity = 32;
        mdec->input_words = 0;
        mdec->busy = true;
    } else {
        mdec->remaining = 0;
        mdec->input_capacity = 0;
        mdec->input_words = 0;
        mdec->busy = false;
        mdec->status_low = cmd.word_count;
    }
}
