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
    sio0->transfer_active = false;
    sio0->transfer_cycles = 0;
    sio0->ack_level = false;
    sio0->active = Sio0Device::None;

    for (u32 i = 0; i < 2; i++) {
        sio0->port[i].pad.phase = 0;
        sio0->port[i].pad.tx = 0xFF;
        sio0->port[i].pad.ack = false;
        memory_card_reset_protocol(&sio0->port[i].card);
    }
}

void sio0_reset(Sio0* sio0) {
    CHECK(sio0);
    sio0->mode = 0;
    sio0->control = 0;
    sio0->baud = 0;
    sio0->irq = false;
    sio0->ack_level = false;
    sio0->rx_ready = false;
    sio0->rx = 0xFF;
    sio0->pending_byte = 0;
    sio0->response = 0xFF;
    sio0->transfer_cycles = 0;
    sio0->transfer_active = false;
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
        value = SIO0_STAT_TX_READY;
        if (!sio0->transfer_active) {
            value |= SIO0_STAT_TX_IDLE;
        }
        if (sio0->rx_ready) {
            value |= SIO0_STAT_RX_READY;
        }
        if (sio0->ack_level) {
            value |= SIO0_STAT_DSR;
        }
        if (sio0->irq) {
            value |= SIO0_STAT_IRQ;
        }
        break;
    case SIO0_OFFSET_MODE:
        // MODE at 48h, CTRL at 4Ah, in one bus word.
        value = (u32)sio0->mode | ((u32)sio0->control << 16);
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
        sio0->rx_ready = false;
    }
    return result;
}

static void sio0_start_transfer(Sio0* sio0, u8 byte) {
    // TXEN gates transmission; RXEN forces a receive with /CS released.
    if ((sio0->control & (SIO0_CTRL_TXEN | SIO0_CTRL_RXEN)) == 0) {
        return;
    }

    u32 port_index = (sio0->control & SIO0_CTRL_PORT) ? 1 : 0;
    Sio0Port* port = &sio0->port[port_index];

    sio0->pending_byte = byte;
    sio0->response = 0xFF;
    if ((sio0->control & SIO0_CTRL_CS) != 0) {
        if (sio0->active == Sio0Device::Pad) {
            sio0->response = port->pad.tx;
        } else if (sio0->active == Sio0Device::Card) {
            sio0->response = port->card.tx;
        }
    }

    sio0->ack_level = false;
    sio0->transfer_cycles = SIO0_TRANSFER_CYCLES;
    sio0->transfer_active = true;
}

static void sio0_write_ctrl(Sio0* sio0, u16 value) {
    if ((value & SIO0_CTRL_RESET) != 0) {
        sio0_reset(sio0);
        return;
    }

    u16 next = (u16)(value & ~(SIO0_CTRL_ACK | SIO0_CTRL_RESET));
    u16 changed = (u16)((sio0->control ^ next) & (SIO0_CTRL_CS | SIO0_CTRL_PORT));
    sio0->control = next;

    // CTRL.4 acknowledges the sticky SIO0 interrupt; I_STAT is acknowledged
    // separately by the interrupt controller.
    if ((value & SIO0_CTRL_ACK) != 0) {
        sio0->irq = false;
    }

    // A new /CS frame or a port change starts a new packet.
    if (changed != 0) {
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
        sio0_start_transfer(sio0, (u8)data);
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

static bool sio0_complete_transfer(Sio0* sio0) {
    sio0->transfer_active = false;
    sio0->transfer_cycles = 0;
    sio0->rx = sio0->response;
    sio0->rx_ready = true;

    u32 port_index = (sio0->control & SIO0_CTRL_PORT) ? 1 : 0;
    Sio0Port* port = &sio0->port[port_index];
    bool cs = (sio0->control & SIO0_CTRL_CS) != 0;

    if (cs) {
        if (sio0->active == Sio0Device::None) {
            u16 buttons = sio0->pad_input ? sio0->pad_input(sio0->pad_input_ctx)
                                          : PAD_BUTTONS_RELEASED;
            if (port->pad.present) {
                pad_receive(&port->pad, sio0->pending_byte, buttons);
                if (port->pad.phase != 0) {
                    sio0->active = Sio0Device::Pad;
                }
            }
            if (sio0->active == Sio0Device::None && port->card.data) {
                if (memory_card_receive(&port->card, sio0->pending_byte)) {
                    sio0->active = Sio0Device::Card;
                }
            }
        } else if (sio0->active == Sio0Device::Pad) {
            pad_receive(&port->pad, sio0->pending_byte, port->pad.buttons);
        } else {
            memory_card_receive(&port->card, sio0->pending_byte);
        }
    }

    bool ack = false;
    if (cs) {
        if (sio0->active == Sio0Device::Pad) {
            ack = port->pad.ack;
        } else if (sio0->active == Sio0Device::Card) {
            ack = port->card.ack;
        }
    }

    sio0->ack_level = ack;
    if (!ack) {
        sio0->active = Sio0Device::None;
        return false;
    }
    sio0->irq = true;
    return true;
}

bool sio0_step(Sio0* sio0, u32 cycles) {
    DCHECK(sio0);
    if (!sio0->transfer_active) {
        return false;
    }
    if (sio0->transfer_cycles > cycles) {
        sio0->transfer_cycles -= cycles;
        return false;
    }
    return sio0_complete_transfer(sio0);
}

bool sio0_complete_at_ack(Sio0* sio0) {
    DCHECK(sio0);
    if (!sio0->transfer_active) {
        return false;
    }
    return sio0_complete_transfer(sio0);
}
