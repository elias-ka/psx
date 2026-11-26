#pragma once

#include "base.h"

// SIO1 serial port. ps1_docs/sio/serialinterfacessio.md, ps1_docs/system/iomap.md
//
// The port is hardwired to asynchronous mode and has no peer in the emulated
// console, so the transmitter is always ready and the receiver never delivers.
enum : u32 {
    SIO1_BASE = 0x1F801050,
    SIO1_SIZE = 0x10,
    SIO1_IO_OFFSET = SIO1_BASE - 0x1F801000,

    SIO1_OFFSET_DR = 0x0,
    SIO1_OFFSET_SR = 0x4,
    SIO1_OFFSET_MR = 0x8,
    SIO1_OFFSET_CR = 0xA,
    SIO1_OFFSET_INTERNAL = 0xC,
    SIO1_OFFSET_BR = 0xE,
};

enum : u32 {
    SIO1_SR_TX_READY = 1u << 0,
    SIO1_SR_RX_READY = 1u << 1,
    SIO1_SR_TX_IDLE = 1u << 2,
    SIO1_SR_CTS = 1u << 8,
    SIO1_SR_IRQ = 1u << 9,
};

enum : u32 {
    SIO1_CR_TXEN = 1u << 0,
    SIO1_CR_RXEN = 1u << 2,
    SIO1_CR_ERRRST = 1u << 4,
    SIO1_CR_INTRST = 1u << 6,
    SIO1_CR_TXIEN = 1u << 10,
};

struct Sio1 {
    u16 mode;
    u16 control;
    u16 baud;
    u16 internal;

    // Sticky source-8 request. Set when TXIEN is enabled or a byte finishes,
    // cleared by CR bit 4 or bit 6.
    bool irq;
};

void sio1_reset(Sio1* sio1);

// Offsets are relative to SIO1_BASE.
u32 sio1_read(Sio1* sio1, u32 offset, u32 width);
void sio1_write(Sio1* sio1, u32 offset, u32 value, u32 width);

// Returns true while interrupt source 8 is requested.
bool sio1_step(Sio1* sio1, u32 cycles);
