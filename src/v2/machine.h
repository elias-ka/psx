#pragma once

#include "base.h"
#include "bus.h"
#include "cdrom.h"
#include "cpu.h"
#include "dma.h"
#include "gpu.h"
#include "interrupts.h"
#include "pad.h"
#include "sio0.h"
#include "spu.h"
#include "timers.h"

struct MachineConfig {
    u8 const* bios = nullptr;
    iz bios_len = 0;
    PadInputFn pad_input = nullptr;
    void* pad_input_ctx = nullptr;
    Disc const* disc = nullptr;
    SpuAudioSink* audio_sink = nullptr;
    bool trace_cd = false;
};

struct Machine {
    Arena* persistent;
    Bus bus;
    Cpu cpu;
    Gpu gpu;
    Cdrom cdrom;
    Interrupts interrupts;
    Dma dma;
    Timers timers;
    Sio0 sio0;
    Spu spu;
    u32 timer_irq_levels;
    u8 io_regs[0x1000];
};

Machine* machine_create(Arena* persistent, MachineConfig const& config);
void machine_reset(Machine* machine);
u32 machine_step(Machine* machine);
