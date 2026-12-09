#pragma once

#include "base.h"
#include "bit_field.h"

// Macroblock decoder. ps1_docs/cpu/mdec/macroblockdecodermdec.md
enum : u32 {
    MDEC_BASE = 0x1F801820,
    MDEC_SIZE = 8,
    MDEC_INPUT_WORDS = 65536,
    MDEC_INPUT_FIFO_WORDS = 32,
    MDEC_OUTPUT_BYTES = 1024 * 1024,
};

struct Mdec {
    // Uploaded tables. They survive reset, as on hardware.
    u16 quant_y[64];
    u16 quant_uv[64];
    s16 scale[64];

    u32* input;
    u8* output;

    // MDEC1 control enables (stored bits 29-30 only).
    // ps1_docs/cpu/mdec/macroblockdecodermdec.md, MDEC1 Control/Reset.
    union {
        u32 control;
        BitField<29, 1, u32> control_data_out_enable;
        BitField<30, 1, u32> control_data_in_enable;
    };
    u32 command;
    u32 remaining;
    u32 status_low;
    iz input_words;
    iz input_capacity;
    iz output_bytes;
    iz output_read;
    u8 depth; // 0=4bpp, 1=8bpp, 2=24bpp, 3=15bpp
    bool signed_output;
    bool bit15;
    bool busy;
    bool reset_state;
};

void mdec_init(Mdec* mdec, u32* input, u8* output);
void mdec_reset(Mdec* mdec);

// Offsets are relative to MDEC_BASE; offset 0 is the command/data port and
// offset 4 is the status/control port.
u32 mdec_read(Mdec* mdec, u32 offset);
void mdec_write(Mdec* mdec, u32 offset, u32 value);
