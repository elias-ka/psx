#pragma once

#include "base.h"
#include "memory_card.h"
#include "pad.h"

// ps1_docs/sio/serialinterfacessio.md
enum : u32 {
    SIO0_BASE = 0x1F801040,
    SIO0_SIZE = 0x10,
    SIO0_IO_OFFSET = SIO0_BASE - 0x1F801000,

    SIO0_OFFSET_DR = 0x0,
    SIO0_OFFSET_STAT = 0x4,
    SIO0_OFFSET_MODE = 0x8,
    SIO0_OFFSET_CTRL = 0xA,
    SIO0_OFFSET_BAUD = 0xE,
};

enum : u32 {
    SIO0_STAT_TX_READY = 1u << 0,
    SIO0_STAT_RX_READY = 1u << 1,
    SIO0_STAT_TX_IDLE = 1u << 2,
    SIO0_STAT_DSR = 1u << 7,
    SIO0_STAT_IRQ = 1u << 9,
};

enum : u32 {
    SIO0_CTRL_TXEN = 1u << 0,
    SIO0_CTRL_CS = 1u << 1,
    SIO0_CTRL_RXEN = 1u << 2,
    SIO0_CTRL_ACK = 1u << 4,
    SIO0_CTRL_RESET = 1u << 6,
    SIO0_CTRL_TXINTEN = 1u << 10,
    SIO0_CTRL_RXINTEN = 1u << 11,
    SIO0_CTRL_ACKINTEN = 1u << 12,
    SIO0_CTRL_PORT = 1u << 13,
};

// The address byte selects the device; the reply is exchanged in the same
// service pass and the controller interrupt follows a cycle window later.
// ps1_docs/sio/serialinterfacessio.md and controller request timing.
inline constexpr u32 SIO0_TRANSFER_CYCLES = 1500;

struct Pad {
    u16 buttons; // active low, sampled when the address byte matches
    u8 phase;
    u8 tx;
    bool ack;
    bool present;
};

struct Sio0Port {
    Pad pad;
    MemoryCard card;
};

enum class Sio0Device : u8 {
    None,
    Pad,
    Card,
};

struct Sio0 {
    u16 mode;
    u16 control;
    u16 baud;

    bool irq;        // STAT.9, stays requested until CTRL.4
    bool ack;        // STAT.7, live /ACK input
    bool rx_pending; // STAT.1
    u8 rx;
    u32 irq_wait_cycles; // cycles until the ACK interrupt is requested

    PadInputFn pad_input;
    void* pad_input_ctx;

    Sio0Device active;
    Sio0Port port[2];
};

void sio0_reset(Sio0* sio0);

// Offsets are relative to SIO0_BASE.
u32 sio0_read(Sio0* sio0, u32 offset, u32 width);
void sio0_write(Sio0* sio0, u32 offset, u32 value, u32 width);

// Advances the controller interrupt timing. Returns true while interrupt
// source 7 is requested.
bool sio0_step(Sio0* sio0, u32 cycles);
