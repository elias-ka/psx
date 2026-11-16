#include "tty.h"

#include "cpu.h"

void tty_reset(Tty* tty) {
    tty->len = 0;
    tty->overflow = false;
}

static void tty_putc(Tty* tty, char c) {
    if (tty->len >= (iz)sizeof(tty->data)) {
        tty->overflow = true;
        return;
    }
    tty->data[tty->len++] = c;
}

Str tty_str(Tty* tty) { return {(u8*)tty->data, tty->len}; }

bool tty_contains(Tty* tty, Str needle) { return str_contains(tty_str(tty), needle); }

void tty_poll_bios(Tty* tty, Cpu* cpu) {
    u32 pc = cpu->pc & 0x1FFFFFFF;
    u32 call = cpu->gpr[9];
    if ((pc == 0xA0 && call == 0x3C) || (pc == 0xB0 && call == 0x3D)) {
        tty_putc(tty, (char)cpu->gpr[4]);
    }
}
