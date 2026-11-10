#pragma once

#include "base.h"

struct Cpu;

inline constexpr iz TTY_CAPACITY = 64 << 10;

struct Tty {
    char data[TTY_CAPACITY];
    iz len;
    bool overflow;
};

void tty_reset(Tty* tty);
void tty_putc(Tty* tty, char c);
Str tty_str(Tty* tty);
bool tty_contains(Tty* tty, Str needle);

// Capture characters written through the BIOS TTY hooks.
void tty_poll_bios(Tty* tty, Cpu* cpu);
