#pragma once

#include "base.h"

// Three 16-bit root counters. ps1_docs/system/timers.md
enum : u32 {
    TIMERS_BASE = 0x1F801100,
    TIMERS_SIZE = 0x30,
    TIMERS_COUNT = 3,
    TIMERS_STRIDE = 0x10,
};

struct TimerChannel {
    u16 counter;
    u16 mode;
    u16 target;

    // Bit 10 of the mode register: toggle state for LEVL mode.
    bool intf;
    bool equf;
    bool ovff;
    bool one_shot_done;
    bool irq_line;
    bool pulse_restore; // pulse mode: INTF is low until the next step
    bool sync_started;  // GATM=3: the first hblank/vblank has occurred
    u32 sub_cycles;
    u32 ext_accumulator;
};

struct Timers {
    TimerChannel channel[TIMERS_COUNT];
};

void timers_reset(Timers* timers);

// Offset is relative to TIMERS_BASE.
u32 timers_read(Timers* timers, u32 offset, u32 width);
void timers_write(Timers* timers, u32 offset, u32 value, u32 width);

// Advances every counter and returns the current IRQ line mask (bits 0..2).
// `hblank_ticks` and `vblank_ticks` are the scanline and field events in this
// step; a pulse line is true for exactly one step and callers raise the
// interrupt on a zero-to-one transition.
u32 timers_step(Timers* timers, u32 cycles, u32 hblank_ticks, u32 vblank_ticks);
