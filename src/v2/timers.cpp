#include "timers.h"

// ps1_docs/system/timers.md
enum : u16 {
    TIMER_MODE_GATF = 1u << 0,
    TIMER_MODE_GATM_MASK = 3u << 1,
    TIMER_MODE_GATM_SHIFT = 1,
    TIMER_MODE_ZRET = 1u << 3,
    TIMER_MODE_CMP = 1u << 4,
    TIMER_MODE_OVFL = 1u << 5,
    TIMER_MODE_REPT = 1u << 6,
    TIMER_MODE_LEVL = 1u << 7,
    TIMER_MODE_EXTC = 1u << 8,
    TIMER_MODE_PSCL = 1u << 9,
    TIMER_MODE_INTF = 1u << 10,
    TIMER_EQUF = 1u << 11,
    TIMER_OVFF = 1u << 12,
};

static TimerChannel* channel_for(Timers* timers, u32 offset, u32* reg) {
    if (offset >= TIMERS_SIZE) {
        return nullptr;
    }
    u32 index = offset / TIMERS_STRIDE;
    if (index >= TIMERS_COUNT) {
        return nullptr;
    }
    *reg = offset % TIMERS_STRIDE;
    return &timers->channel[index];
}

static u16 mode_value(TimerChannel const* channel) {
    return (u16)((channel->mode & 0x3FF) | (channel->intf ? TIMER_MODE_INTF : 0) |
                 (channel->equf ? TIMER_EQUF : 0) | (channel->ovff ? TIMER_OVFF : 0));
}

static u16 register_value(TimerChannel const* channel, u32 reg) {
    switch (reg) {
    case 0:
        return channel->counter;
    case 4:
        return mode_value(channel);
    case 8:
        return channel->target;
    default:
        return 0;
    }
}

static void write_mode(TimerChannel* channel, u16 value) {
    channel->mode = (u16)(value & 0x3FF);
    // A mode write sets INTF, the no-request state. ps1_docs/system/timers.md
    channel->intf = true;
    channel->counter = 0;
    channel->equf = false;
    channel->ovff = false;
    channel->one_shot_done = false;
    channel->irq_line = false;
    channel->pulse_restore = false;
    channel->sync_started = false;
    channel->sub_cycles = 0;
    channel->ext_accumulator = 0;
}

static void write_register(TimerChannel* channel, u32 reg, u16 value) {
    switch (reg) {
    case 0:
        channel->counter = value;
        break;
    case 4:
        write_mode(channel, value);
        break;
    case 8:
        channel->target = value;
        break;
    default:
        break;
    }
}

void timers_reset(Timers* timers) {
    CHECK(timers);
    mem_zero(timers, (iz)sizeof(*timers));
}

u32 timers_read(Timers* timers, u32 offset, u32 width) {
    u32 reg = 0;
    TimerChannel* channel = channel_for(timers, offset, &reg);
    if (!channel || width == 0) {
        return 0;
    }
    if (width > 4) {
        width = 4;
    }

    u8 block[TIMERS_STRIDE] = {};
    u16 count = channel->counter;
    u16 mode = mode_value(channel);
    u16 target = channel->target;
    block[0] = (u8)(count & 0xFF);
    block[1] = (u8)(count >> 8);
    block[4] = (u8)(mode & 0xFF);
    block[5] = (u8)(mode >> 8);
    block[8] = (u8)(target & 0xFF);
    block[9] = (u8)(target >> 8);

    u32 value = 0;
    for (u32 i = 0; i < width && reg + i < TIMERS_STRIDE; i++) {
        value |= (u32)block[reg + i] << (i * 8);
    }

    // Reading the mode register clears the compare/overflow flags.
    if (reg < 6 && reg + width > 4) {
        channel->equf = false;
        channel->ovff = false;
    }
    return value;
}

void timers_write(Timers* timers, u32 offset, u32 value, u32 width) {
    u32 reg = 0;
    TimerChannel* channel = channel_for(timers, offset, &reg);
    if (!channel || width == 0) {
        return;
    }
    if (width > 4) {
        width = 4;
    }
    offset = reg;

    for (u32 base = 0; base < TIMERS_STRIDE; base += 4) {
        if (offset + width <= base || offset >= base + 2) {
            continue;
        }
        u16 current = register_value(channel, base);
        for (u32 i = 0; i < 2; i++) {
            u32 position = base + i;
            if (position < offset || position >= offset + width) {
                continue;
            }
            u32 shift = (position - offset) * 8;
            current = (u16)((current & ~(0xFFu << (i * 8))) |
                            (((value >> shift) & 0xFF) << (i * 8)));
        }
        write_register(channel, base, current);
    }
}

static void timer_irq(TimerChannel* channel) {
    if ((channel->mode & TIMER_MODE_REPT) == 0) {
        if (channel->one_shot_done) {
            return;
        }
        channel->one_shot_done = true;
    }

    if ((channel->mode & TIMER_MODE_LEVL) != 0) {
        channel->intf = !channel->intf;
        if (!channel->intf) {
            channel->irq_line = true;
        }
    } else {
        // Pulse mode reads INTF=1 except while the request is signalled;
        // the flag returns at the next step.
        channel->intf = false;
        channel->pulse_restore = true;
        channel->irq_line = true;
    }
}

static void timer_tick(TimerChannel* channel) {
    channel->counter = (u16)(channel->counter + 1);

    bool compare = channel->counter == channel->target;
    bool overflow = channel->counter == 0xFFFF;
    if (compare) {
        channel->equf = true;
    }
    if (overflow) {
        channel->ovff = true;
    }

    bool request = (compare && (channel->mode & TIMER_MODE_CMP) != 0) ||
                   (overflow && (channel->mode & TIMER_MODE_OVFL) != 0);
    if (request) {
        timer_irq(channel);
    }

    if ((compare && (channel->mode & TIMER_MODE_ZRET) != 0) || overflow) {
        channel->counter = 0;
    }
}

u32 timers_step(Timers* timers, u32 cycles, u32 hblank_ticks, u32 vblank_ticks) {
    DCHECK(timers);
    u32 mask = 0;
    for (u32 i = 0; i < TIMERS_COUNT; i++) {
        TimerChannel* channel = &timers->channel[i];
        channel->irq_line = false;
        if (channel->pulse_restore) {
            channel->intf = true;
            channel->pulse_restore = false;
        }

        u32 ticks = 0;
        if (i != 2 && (channel->mode & TIMER_MODE_EXTC) != 0) {
            if (i == 0) {
                // Timer0 dotclock: 53.2224 MHz / 33.8688 MHz ~= 11/7.
                channel->ext_accumulator += cycles * 11;
                ticks = channel->ext_accumulator / 7;
                channel->ext_accumulator %= 7;
            } else {
                // Timer1 hblank: one tick per scanline event.
                ticks = hblank_ticks;
            }
        } else if (i == 2 && (channel->mode & TIMER_MODE_PSCL) != 0) {
            channel->sub_cycles += cycles;
            ticks = channel->sub_cycles / 8;
            channel->sub_cycles %= 8;
        } else {
            ticks = cycles;
        }

        // GATF/GATM synchronization. ps1_docs/system/timers.md
        bool gated = (channel->mode & TIMER_MODE_GATF) != 0;
        u32 gatm = (channel->mode & TIMER_MODE_GATM_MASK) >> TIMER_MODE_GATM_SHIFT;
        u32 sync_events = i == 0 ? hblank_ticks : (i == 1 ? vblank_ticks : 0u);
        if (gated) {
            if (i == 2) {
                // 0/3 stop the counter at its current value; 1/2 free-run.
                if (gatm == 0 || gatm == 3) {
                    ticks = 0;
                }
            } else if (gatm == 3 && !channel->sync_started) {
                // Pause until the first event, then free-run.
                if (sync_events != 0) {
                    channel->sync_started = true;
                } else {
                    ticks = 0;
                }
            }
        }

        for (u32 tick = 0; tick < ticks; tick++) {
            timer_tick(channel);
        }
        if (gated && (i == 0 || i == 1) && gatm == 1 && sync_events != 0) {
            channel->counter = 0;
        }
        if (channel->irq_line) {
            mask |= 1u << i;
        }
    }
    return mask;
}
