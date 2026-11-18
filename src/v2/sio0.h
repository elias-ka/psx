#pragma once

#include "base.h"
#include "memory_card.h"
#include "pad.h"

// ps1_docs/sio/serialinterfacessio.md
enum : u32 {
    SIO0_BASE = 0x1F801040,
    SIO0_SIZE = 0x20,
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
    SIO0_CTRL_PORT = 1u << 13,
};

// Time from a data-register write to the device response. Real hardware raises
// the ACK interrupt about 1500 cycles after the byte starts. The firmware
// acknowledges I_STAT before waiting, so sio0_complete_at_ack forces the
// completion at that point and this delay is the fallback for software that
// does not acknowledge first.
// ps1_docs/sio/controllersandmemorycards/controller-and-memory-card-overview.md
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

    bool irq;       // STAT.9, sticky until CTRL.4 or reset
    bool ack_level; // STAT.7, live /ACK input
    bool rx_ready;
    u8 rx;

    u8 pending_byte;
    u8 response;
    u32 transfer_cycles;
    bool transfer_active;

    PadInputFn pad_input;
    void* pad_input_ctx;

    Sio0Device active;
    Sio0Port port[2];
};

void sio0_reset(Sio0* sio0);

// Offsets are relative to SIO0_BASE.
u32 sio0_read(Sio0* sio0, u32 offset, u32 width);
void sio0_write(Sio0* sio0, u32 offset, u32 value, u32 width);

// Advances the transfer clock. Returns true when this step should raise
// interrupt source 7.
bool sio0_step(Sio0* sio0, u32 cycles);

// Forces the in-flight transfer to complete now. The controller firmware
// acknowledges I_STAT before waiting for the new request, so completing at
// that acknowledge keeps the request from being cleared by the acknowledge
// itself.
bool sio0_complete_at_ack(Sio0* sio0);
