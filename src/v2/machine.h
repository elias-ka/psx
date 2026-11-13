#pragma once

#include "base.h"
#include "bus.h"
#include "cpu.h"
#include "dma.h"
#include "gpu.h"
#include "interrupts.h"
#include "timers.h"

inline constexpr u32 MACHINE_CPU_CYCLES_PER_STEP = 3;

struct Machine {
    Arena* persistent;
    Arena* frame_scratch;
    Bus bus;
    Cpu cpu;
    Gpu gpu;
    Interrupts interrupts;
    Dma dma;
    Timers timers;
    u32 timer_irq_levels;
    u8 io_regs[0x1000];
};

Machine* machine_create(Arena* persistent, Arena* frame_scratch, u8 const* bios, iz bios_len);
void machine_reset(Machine* machine);
void machine_frame_begin(Machine* machine);
u32 machine_step(Machine* machine);
void machine_run_frame(Machine* machine);
