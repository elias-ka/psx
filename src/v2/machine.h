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

// Devices advance on a batch boundary instead of on every instruction. Thirty
// two CPU cycles is ~0.95 us: far below a scanline (2152.5 cycles) or an SPU
// sample (768), and small enough that interrupt latency stays negligible. The
// trade-off is deliberate: device time is exact in total, only coarser in
// granularity. `openspec/changes/fast-core/design.md` records the reasoning.
//
// Two exceptions stay on instruction time: the GPU, so `frame_ready` and
// hblank edges remain exact (its step is a multiply-add in the common case),
// and DMA starts, because software measures a transfer from the instruction
// that requests it and the idle case is a single masked branch.
inline constexpr u32 MACHINE_DEVICE_BATCH_CYCLES = 32;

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
    u32 device_cycles; // cycles the devices have not consumed yet
    u32 device_hblank_ticks; // hblank events owed to the batched devices
    u8 io_regs[0x1000];
};

Machine* machine_create(Arena* persistent, MachineConfig const& config);
void machine_reset(Machine* machine);
u32 machine_step(Machine* machine);
