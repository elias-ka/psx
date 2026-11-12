#include "interrupts.h"

#include "cpu.h"

enum : u32 {
    INTERRUPTS_STAT_OFFSET = 0x0,
    INTERRUPTS_MASK_OFFSET = 0x4,
};

static u32 width_mask(u32 width) {
    switch (width) {
    case 1:
        return 0xFFu;
    case 2:
        return 0xFFFFu;
    default:
        return 0xFFFFFFFFu;
    }
}

void interrupts_reset(Interrupts* interrupts) {
    CHECK(interrupts);
    interrupts->status = 0;
    interrupts->mask = 0;
}

u32 interrupts_read(Interrupts* interrupts, u32 offset, u32 width) {
    CHECK(interrupts);
    u32 value = offset < INTERRUPTS_MASK_OFFSET ? interrupts->status : interrupts->mask;
    u32 shift = (offset & 3u) * 8u;
    return (value >> shift) & width_mask(width);
}

void interrupts_write(Interrupts* interrupts, u32 offset, u32 value, u32 width) {
    CHECK(interrupts);
    (void)width;

    // On-die MMIO writes arrive shifted into the addressed byte lane. The
    // status and mask registers are 16-bit, so the low halfword holds the
    // written value for both the low and high byte accesses.
    // ps1_docs/system/interrupts.md
    u32 raw = value & 0xFFFFu;

    if (offset < INTERRUPTS_MASK_OFFSET) {
        // I_STAT is write-0-to-acknowledge: a zero bit clears its source and a
        // one bit leaves it unchanged.
        interrupts->status &= raw;
        interrupts->status &= INTERRUPTS_SOURCE_MASK;
    } else {
        interrupts->mask = raw & INTERRUPTS_SOURCE_MASK;
    }
}

void interrupts_raise(Interrupts* interrupts, u32 source) {
    CHECK(interrupts);
    CHECK(source < INTERRUPTS_SOURCE_COUNT);
    interrupts->status |= 1u << source;
    interrupts->status &= INTERRUPTS_SOURCE_MASK;
}

void interrupts_clear(Interrupts* interrupts, u32 source) {
    CHECK(interrupts);
    CHECK(source < INTERRUPTS_SOURCE_COUNT);
    interrupts->status &= ~(1u << source);
    interrupts->status &= INTERRUPTS_SOURCE_MASK;
}

void interrupts_update_cpu(Interrupts* interrupts, Cpu* cpu) {
    CHECK(interrupts);
    CHECK(cpu);

    // CAUSE.bit10 is the live hardware interrupt line, not a latch. It follows
    // (I_STAT & I_MASK) and must not disturb the software interrupt bits 8-9.
    // ps1_docs/system/interrupts.md
    u32 cause = cpu->cop0[COP0_CAUSE];
    if ((interrupts->status & interrupts->mask) != 0) {
        cause |= CAUSE_IP2;
    } else {
        cause &= ~CAUSE_IP2;
    }
    cpu->cop0[COP0_CAUSE] = cause;
}
