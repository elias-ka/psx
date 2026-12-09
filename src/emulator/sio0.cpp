#include "sio0.h"

// SIO0 links the CPU to the controller and memory card sockets. Both devices
// share the data lines and are selected by the first byte of a packet.
// ps1_docs/sio/serialinterfacessio.md
// ps1_docs/sio/controllersandmemorycards/controller-and-memory-card-overview.md

static void pad_receive(Pad* pad, u8 byte, u16 buttons) {
    if (pad->phase == 0) {
        if (byte != 0x01) {
            pad->tx = 0xFF;
            pad->ack = false;
            return;
        }
        pad->buttons = buttons;
        pad->phase = 1;
        pad->tx = 0x41; // reply to the command byte
        pad->ack = true;
        return;
    }

    // ps1_docs/sio/controllersandmemorycards/controllers-communication-sequence.md
    switch (pad->phase) {
    case 1: // command byte
        if (byte == 0x42) {
            pad->phase = 2;
            pad->tx = 0x5A;
            pad->ack = true;
        } else {
            pad->phase = 0;
            pad->tx = 0xFF;
            pad->ack = false;
        }
        break;
    case 2: // TAP
        pad->phase = 3;
        pad->tx = (u8)(pad->buttons & 0xFF);
        pad->ack = true;
        break;
    case 3: // MOT low
        pad->phase = 4;
        pad->tx = (u8)(pad->buttons >> 8);
        pad->ack = true;
        break;
    case 4: // MOT high, end of the digital packet
    default:
        pad->phase = 0;
        pad->tx = 0xFF;
        pad->ack = false;
        break;
    }
}

static void sio0_begin_packet(Sio0* sio0) {
    sio0->ack = false;
    sio0->active = Sio0Device::None;

    for (u32 i = 0; i < 2; i++) {
        sio0->port[i].pad.phase = 0;
        sio0->port[i].pad.tx = 0xFF;
        sio0->port[i].pad.ack = false;
        memory_card_reset_protocol(&sio0->port[i].card);
    }
}

void sio0_reset(Sio0* sio0) {
    DCHECK(sio0);
    sio0->mode = 0;
    sio0->control.value = 0;
    sio0->baud = 0;
    sio0->irq = false;
    sio0->ack = false;
    sio0->rx_pending = false;
    sio0->rx = 0xFF;
    sio0->irq_wait_cycles = 0;
    sio0->active = Sio0Device::None;

    // Inserted devices and the card image survive a machine reset.
    for (u32 i = 0; i < 2; i++) {
        Pad* pad = &sio0->port[i].pad;
        pad->buttons = PAD_BUTTONS_RELEASED;
        pad->phase = 0;
        pad->tx = 0xFF;
        pad->ack = false;
        memory_card_reset_protocol(&sio0->port[i].card);
    }
}

u32 sio0_read(Sio0* sio0, u32 offset, u32 width) {
    DCHECK(sio0);
    if (width == 0) {
        return 0;
    }

    // Read handlers see the byte address and the real width. Build the 32-bit
    // bus word for the slot and shift the addressed byte into place, matching
    // the CPU's little-endian bus.
    u32 reg = offset & ~3u;
    u32 value = 0;
    switch (reg) {
    case SIO0_OFFSET_DR:
        value = sio0->rx;
        break;
    case SIO0_OFFSET_STAT:
        value = SIO0_STAT_TX_READY | SIO0_STAT_TX_IDLE;
        if (sio0->rx_pending) {
            value |= SIO0_STAT_RX_READY;
        }
        if (sio0->ack) {
            value |= SIO0_STAT_DSR;
        }
        if (sio0->irq) {
            value |= SIO0_STAT_IRQ;
        }
        // The ACK input latch is cleared by reading the status register.
        sio0->ack = false;
        break;
    case SIO0_OFFSET_MODE:
        // MODE at 48h, CTRL at 4Ah, in one bus word.
        value = (u32)sio0->mode | ((u32)sio0->control.value << 16);
        break;
    case 0xC:
        // BAUD at 4Eh occupies the high half of the 4Ch bus word.
        value = (u32)sio0->baud << 16;
        break;
    default:
        return 0;
    }

    u32 shift = (offset & 3u) * 8u;
    u32 result = (value >> shift) & width_mask(width);

    // Reading the first data entry pops it from the receive latch. Wider reads
    // pop one entry; the FIFO-depth approximation is recorded in design.md.
    if (reg == SIO0_OFFSET_DR && (offset & 3u) == 0) {
        sio0->rx_pending = false;
    }
    return result;
}

// The byte exchange happens in the same service pass: the reply is the
// device's pending byte, and the device advances to its next state.
static void sio0_exchange(Sio0* sio0, u8 byte) {
    u32 port_index = sio0->control.port_select ? 1 : 0;
    Sio0Port* port = &sio0->port[port_index];

    sio0->rx_pending = true;

    if (sio0->active == Sio0Device::None) {
        if (byte == 0x01) {
            sio0->active = Sio0Device::Pad;
        } else if (byte == 0x81) {
            sio0->active = Sio0Device::Card;
        }
    }

    if (sio0->active == Sio0Device::Pad) {
        if (!port->pad.present) {
            sio0->rx = 0xFF;
            sio0->active = Sio0Device::None;
            return;
        }
        sio0->rx = port->pad.tx;
        // The pad latches buttons at phase 0; later phases reuse the latch.
        // Sampling the host callback on every byte would discard the result
        // whenever phase != 0.
        u16 buttons = port->pad.buttons;
        if (port->pad.phase == 0 && sio0->pad_input) {
            buttons = sio0->pad_input(sio0->pad_input_ctx);
        }
        pad_receive(&port->pad, byte, buttons);
        sio0->ack = port->pad.ack;
        if (sio0->ack) {
            sio0->irq_wait_cycles = SIO0_TRANSFER_CYCLES;
        }
        if (!sio0->ack) {
            sio0->active = Sio0Device::None;
        }
        return;
    }

    if (sio0->active == Sio0Device::Card) {
        if (!port->card.data) {
            sio0->rx = 0xFF;
            sio0->active = Sio0Device::None;
            return;
        }
        sio0->rx = port->card.tx;
        memory_card_receive(&port->card, byte);
        sio0->ack = port->card.ack;
        if (sio0->ack) {
            sio0->irq_wait_cycles = SIO0_TRANSFER_CYCLES;
        }
        if (!sio0->ack) {
            sio0->active = Sio0Device::None;
        }
        return;
    }

    sio0->rx = 0xFF;
}

static void sio0_write_ctrl(Sio0* sio0, u16 value) {
    Sio0ControlBits bits;
    bits.value = value;
    if (bits.reset) {
        sio0_reset(sio0);
        return;
    }

    bool acknowledge = bits.ack != 0;
    bits.ack = 0;
    bits.reset = 0;
    sio0->control.value = bits.value;

    // CTRL.4 acknowledges the sticky SIO0 request; I_STAT is acknowledged
    // separately by the interrupt controller.
    if (acknowledge) {
        sio0->irq = false;
    }

    // Releasing /CS ends the packet and resets the addressed devices.
    if (sio0->control.chip_select == 0) {
        sio0_begin_packet(sio0);
    }
}

void sio0_write(Sio0* sio0, u32 offset, u32 value, u32 width) {
    (void)width;
    DCHECK(sio0);

    // On-die MMIO stores arrive as a 32-bit write shifted into the addressed
    // byte lane, so recover the source word and dispatch on the exact offset.
    u32 shift = (offset & 3u) * 8u;
    u32 data = shift ? value >> shift : value;

    switch (offset) {
    case SIO0_OFFSET_DR:
        // A transfer starts only when TXEN is set (and the port is selected).
        if (sio0->control.tx_enable != 0) {
            sio0_exchange(sio0, (u8)data);
        }
        break;
    case SIO0_OFFSET_MODE:
        sio0->mode = (u16)data;
        break;
    case SIO0_OFFSET_CTRL:
        sio0_write_ctrl(sio0, (u16)data);
        break;
    case SIO0_OFFSET_BAUD:
        sio0->baud = (u16)data;
        break;
    default:
        break;
    }
}

bool sio0_step(Sio0* sio0, u32 cycles) {
    DCHECK(sio0);

    // The controller request is raised about 1500 cycles after the byte, so
    // the kernel's stale-IRQ acknowledge (~400 cycles) cannot clear it.
    // ps1_docs/sio/serialinterfacessio.md
    if (sio0->irq_wait_cycles > 0) {
        if (sio0->irq_wait_cycles > cycles) {
            sio0->irq_wait_cycles -= cycles;
        } else {
            sio0->irq_wait_cycles = 0;
            sio0->irq = true;
            sio0->ack = false;
        }
    }

    // The request stays asserted until software acknowledges it, so it is
    // re-raised on every service pass.
    return sio0->irq;
}
