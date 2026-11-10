#pragma once

#include "base.h"

enum : u32 {
    BUS_RAM_BASE = 0x00000000,
    BUS_RAM_SIZE = 0x200000,
    BUS_RAM_MIRROR_SIZE = 0x800000,
    BUS_SCRATCH_BASE = 0x1F800000,
    BUS_SCRATCH_SIZE = 0x400,
    BUS_BIOS_BASE = 0x1FC00000,
    BUS_BIOS_SIZE = 0x80000,
    BUS_BIOS_MIRROR_END = 0x20000000,
};

enum class RegionKind : u8 {
    OnDie,
    Sbus8,
    Sbus16,
};

using BusReadFn = u32 (*)(void* ctx, u32 offset, u32 width);
using BusWriteFn = void (*)(void* ctx, u32 offset, u32 value, u32 width);

struct Region {
    u32 base;
    u32 size;
    BusReadFn read;
    BusWriteFn write;
    void* ctx;
    RegionKind kind;
};

struct WriteQueueEntry {
    u32 addr;
    u32 value;
    u8 width;
};

struct Bus {
    u8* ram;
    u8* bios;
    u8* scratch;

    Region io[16];
    iz io_count;

    u32 ram_mirror_size;
    bool bios_mirror_enabled;
    u32 cache_control;
    WriteQueueEntry write_queue[4];
    u8 write_queue_count;
    bool fault;
};

void bus_init(Bus* bus, u8* ram, u8* bios, u8* scratch);
void bus_reset(Bus* bus);

bool bus_register(Bus* bus, u32 base, u32 size, BusReadFn read, BusWriteFn write, void* ctx,
                  RegionKind kind);
void bus_set_ram_mirror(Bus* bus, bool enabled);
void bus_set_bios_mirror(Bus* bus, bool enabled);

u32 bus_read8(Bus* bus, u32 addr);
u32 bus_read16(Bus* bus, u32 addr);
u32 bus_read32(Bus* bus, u32 addr);

void bus_write8(Bus* bus, u32 addr, u32 value);
void bus_write16(Bus* bus, u32 addr, u32 value);
void bus_write32(Bus* bus, u32 addr, u32 value);

void bus_flush_write_queue(Bus* bus);
bool bus_is_fetchable(Bus* bus, u32 addr);
