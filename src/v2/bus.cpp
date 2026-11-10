#include "bus.h"

static u32 load_width(u8 const* p, u32 width) {
    switch (width) {
    case 1:
        return p[0];
    case 2:
        return (u32)p[0] | ((u32)p[1] << 8);
    case 4:
        return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
    default:
        return 0;
    }
}

static void store_width(u8* p, u32 value, u32 width) {
    switch (width) {
    case 1:
        p[0] = (u8)value;
        break;
    case 2:
        p[0] = (u8)value;
        p[1] = (u8)(value >> 8);
        break;
    case 4:
        p[0] = (u8)value;
        p[1] = (u8)(value >> 8);
        p[2] = (u8)(value >> 16);
        p[3] = (u8)(value >> 24);
        break;
    default:
        break;
    }
}

static bool is_kseg1(u32 addr) { return (addr & 0xE0000000) == 0xA0000000; }

static Region* find_region(Bus* bus, u32 paddr) {
    for (iz i = 0; i < bus->io_count; i++) {
        Region* region = &bus->io[i];
        if (paddr >= region->base && paddr < region->base + region->size) {
            return region;
        }
    }
    return nullptr;
}

void bus_init(Bus* bus, u8* ram, u8* bios, u8* scratch) {
    CHECK(bus);
    CHECK(ram);
    CHECK(bios);
    CHECK(scratch);
    mem_zero(bus, (iz)sizeof(*bus));
    bus->ram = ram;
    bus->bios = bios;
    bus->scratch = scratch;
    bus_reset(bus);
}

void bus_reset(Bus* bus) {
    CHECK(bus);
    bus->write_queue_count = 0;
    bus->fault = false;
    bus->ram_mirror_size = BUS_RAM_MIRROR_SIZE;
    bus->bios_mirror_enabled = false;
    bus->cache_control = 0;
}

bool bus_register(Bus* bus, u32 base, u32 size, BusReadFn read, BusWriteFn write, void* ctx,
                  RegionKind kind) {
    CHECK(bus);
    CHECK(read);
    CHECK(write);
    if (bus->io_count >= (iz)countof(bus->io)) {
        return false;
    }
    Region* region = &bus->io[bus->io_count++];
    region->base = base;
    region->size = size;
    region->read = read;
    region->write = write;
    region->ctx = ctx;
    region->kind = kind;
    return true;
}

void bus_set_ram_mirror(Bus* bus, bool enabled) {
    bus->ram_mirror_size = enabled ? BUS_RAM_MIRROR_SIZE : BUS_RAM_SIZE;
}

void bus_set_bios_mirror(Bus* bus, bool enabled) { bus->bios_mirror_enabled = enabled; }

static void write_ram_direct(Bus* bus, u32 paddr, u32 value, u32 width) {
    store_width(bus->ram + (paddr & (BUS_RAM_SIZE - 1)), value, width);
}

static void flush_queue(Bus* bus) {
    for (u8 i = 0; i < bus->write_queue_count; i++) {
        WriteQueueEntry* entry = &bus->write_queue[i];
        write_ram_direct(bus, entry->addr, entry->value, entry->width);
    }
    bus->write_queue_count = 0;
}

void bus_flush_write_queue(Bus* bus) { flush_queue(bus); }

bool bus_is_fetchable(Bus* bus, u32 addr) {
    if (addr >= 0xC0000000) {
        return false;
    }

    u32 paddr = addr & 0x1FFFFFFF;
    if (paddr < bus->ram_mirror_size) {
        return true;
    }
    if (paddr >= BUS_BIOS_BASE && paddr < BUS_BIOS_BASE + BUS_BIOS_SIZE) {
        return true;
    }
    if (bus->bios_mirror_enabled && paddr >= BUS_BIOS_BASE && paddr < BUS_BIOS_MIRROR_END) {
        return true;
    }

    // The PS1 permits instruction fetch from SPU and DMA register space, but
    // not from scratchpad, MDEC, or interrupt control.
    if (paddr >= 0x1F801C00 && paddr < 0x1F801E00) {
        return true;
    }
    if (paddr >= 0x1F801080 && paddr < 0x1F801100) {
        return true;
    }
    return false;
}

static void enqueue_write(Bus* bus, u32 paddr, u32 value, u32 width) {
    if (bus->write_queue_count == (u8)countof(bus->write_queue)) {
        flush_queue(bus);
    }
    WriteQueueEntry* entry = &bus->write_queue[bus->write_queue_count++];
    entry->addr = paddr;
    entry->value = value;
    entry->width = (u8)width;
}

static bool read_memory(Bus* bus, u32 paddr, bool kseg1, u32 width, u32* out) {
    if (paddr < bus->ram_mirror_size) {
        *out = load_width(bus->ram + (paddr & (BUS_RAM_SIZE - 1)), width);
        return true;
    }

    if (paddr >= BUS_BIOS_BASE && paddr < BUS_BIOS_BASE + BUS_BIOS_SIZE) {
        *out = load_width(bus->bios + (paddr - BUS_BIOS_BASE), width);
        return true;
    }

    if (bus->bios_mirror_enabled && paddr >= BUS_BIOS_BASE && paddr < BUS_BIOS_MIRROR_END) {
        *out = load_width(bus->bios + (paddr & (BUS_BIOS_SIZE - 1)), width);
        return true;
    }

    if (!kseg1 && paddr >= BUS_SCRATCH_BASE && paddr < BUS_SCRATCH_BASE + BUS_SCRATCH_SIZE) {
        *out = load_width(bus->scratch + (paddr - BUS_SCRATCH_BASE), width);
        return true;
    }

    return false;
}

static u32 bus_read(Bus* bus, u32 addr, u32 width) {
    bus->fault = false;
    if (addr == 0xFFFE0130u) {
        return bus->cache_control;
    }
    if (addr >= 0xC0000000) {
        bus->fault = true;
        return 0;
    }

    u32 paddr = addr & 0x1FFFFFFF;
    bool kseg1 = is_kseg1(addr);

    // A conservative ordering model: any read observes queued stores.
    flush_queue(bus);

    u32 value = 0;
    if (read_memory(bus, paddr, kseg1, width, &value)) {
        return value;
    }

    Region* region = find_region(bus, paddr);
    if (region) {
        return region->read(region->ctx, paddr - region->base, width);
    }

    bus->fault = true;
    return 0;
}

static void dispatch_write(Region* region, u32 paddr, u32 value, u32 width) {
    u32 offset = paddr - region->base;
    switch (region->kind) {
    case RegionKind::OnDie:
        region->write(region->ctx, offset, value << ((paddr & 3) * 8), 4);
        break;
    case RegionKind::Sbus16:
        if (width == 4) {
            region->write(region->ctx, offset, value & 0xFFFF, 2);
            region->write(region->ctx, offset + 2, value >> 16, 2);
        } else {
            region->write(region->ctx, offset, value, width);
        }
        break;
    case RegionKind::Sbus8:
        if (width == 4) {
            for (u32 i = 0; i < 4; i++) {
                region->write(region->ctx, offset + i, (value >> (i * 8)) & 0xFF, 1);
            }
        } else if (width == 2) {
            region->write(region->ctx, offset, value & 0xFF, 1);
            region->write(region->ctx, offset + 1, (value >> 8) & 0xFF, 1);
        } else {
            region->write(region->ctx, offset, value, 1);
        }
        break;
    }
}

static void bus_write(Bus* bus, u32 addr, u32 value, u32 width) {
    bus->fault = false;
    if (addr == 0xFFFE0130u) {
        bus->cache_control = value;
        return;
    }
    if (addr >= 0xC0000000) {
        bus->fault = true;
        return;
    }

    u32 paddr = addr & 0x1FFFFFFF;
    bool kseg1 = is_kseg1(addr);

    if (kseg1) {
        flush_queue(bus);
    }

    if (paddr < bus->ram_mirror_size) {
        if (kseg1) {
            write_ram_direct(bus, paddr, value, width);
        } else {
            enqueue_write(bus, paddr, value, width);
        }
        return;
    }

    // BIOS ROM is read-only; writes do not modify it.
    if (paddr >= BUS_BIOS_BASE && paddr < BUS_BIOS_BASE + BUS_BIOS_SIZE) {
        return;
    }
    if (bus->bios_mirror_enabled && paddr >= BUS_BIOS_BASE && paddr < BUS_BIOS_MIRROR_END) {
        return;
    }

    if (!kseg1 && paddr >= BUS_SCRATCH_BASE && paddr < BUS_SCRATCH_BASE + BUS_SCRATCH_SIZE) {
        store_width(bus->scratch + (paddr - BUS_SCRATCH_BASE), value, width);
        return;
    }

    Region* region = find_region(bus, paddr);
    if (region) {
        flush_queue(bus);
        dispatch_write(region, paddr, value, width);
        return;
    }

    bus->fault = true;
}

u32 bus_read8(Bus* bus, u32 addr) { return bus_read(bus, addr, 1); }

u32 bus_read16(Bus* bus, u32 addr) { return bus_read(bus, addr, 2); }

u32 bus_read32(Bus* bus, u32 addr) { return bus_read(bus, addr, 4); }

void bus_write8(Bus* bus, u32 addr, u32 value) { bus_write(bus, addr, value & 0xFF, 1); }

void bus_write16(Bus* bus, u32 addr, u32 value) { bus_write(bus, addr, value & 0xFFFF, 2); }

void bus_write32(Bus* bus, u32 addr, u32 value) { bus_write(bus, addr, value, 4); }
