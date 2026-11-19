#include "machine.h"

#include <print>

static u32 machine_io_read(void* ctx, u32 offset, u32 width) {
    Machine* machine = (Machine*)ctx;
    u32 p = offset & 0xFFFu;
    if (p >= CDROM_IO_OFFSET && p < CDROM_IO_OFFSET + CDROM_SIZE) {
        if (!machine->cdrom.disc.present) {
            return 0;
        }
        return cdrom_read(&machine->cdrom, p - CDROM_IO_OFFSET, width);
    }
    if (p >= SIO0_IO_OFFSET && p < SIO0_IO_OFFSET + SIO0_SIZE) {
        return sio0_read(&machine->sio0, p - SIO0_IO_OFFSET, width);
    }
    if (p >= 0x100 && p < 0x100 + TIMERS_SIZE) {
        return timers_read(&machine->timers, p - 0x100, width);
    }
    u32 value = 0;
    for (u32 i = 0; i < width && p + i < (u32)sizeof(machine->io_regs); i++) {
        value |= (u32)machine->io_regs[p + i] << (i * 8);
    }
    return value;
}

static void machine_io_write(void* ctx, u32 offset, u32 value, u32 width) {
    Machine* machine = (Machine*)ctx;
    u32 p = offset & 0xFFFu;
    if (p >= CDROM_IO_OFFSET && p < CDROM_IO_OFFSET + CDROM_SIZE) {
        if (machine->cdrom.disc.present) {
            cdrom_write(&machine->cdrom, p - CDROM_IO_OFFSET, value, width);
        }
        return;
    }
    if (p >= SIO0_IO_OFFSET && p < SIO0_IO_OFFSET + SIO0_SIZE) {
        sio0_write(&machine->sio0, p - SIO0_IO_OFFSET, value, width);
        return;
    }
    if (p >= 0x100 && p < 0x100 + TIMERS_SIZE) {
        timers_write(&machine->timers, p - 0x100, value, width);
        return;
    }
    // COM_DELAY selects the slower BIOS ROM access timing once the CD-ROM
    // code programs it. ps1_docs/cpu/cpuspecifications.md
    if (p == 0x20) {
        bus_set_bios_cycles(&machine->bus, (value >> 16) == 0 ? 33 : 27);
    }
    for (u32 i = 0; i < width && p + i < (u32)sizeof(machine->io_regs); i++) {
        machine->io_regs[p + i] = (u8)(value >> (i * 8));
    }
}

static u32 machine_dummy_read(void*, u32, u32) { return 0xFF; }

static void machine_dummy_write(void*, u32, u32, u32) {}

static u32 machine_gpu_read(void* ctx, u32 offset, u32 width) {
    return gpu_read((Gpu*)ctx, offset, width);
}

static void machine_gpu_write(void* ctx, u32 offset, u32 value, u32 width) {
    gpu_write((Gpu*)ctx, offset, value, width);
}

static u32 machine_interrupts_read(void* ctx, u32 offset, u32 width) {
    Machine* machine = (Machine*)ctx;
    return interrupts_read(&machine->interrupts, offset, width);
}

static void machine_interrupts_write(void* ctx, u32 offset, u32 value, u32 width) {
    Machine* machine = (Machine*)ctx;
    bool acknowledges_controller = offset == 0 && (value & 0x80u) == 0;
    bool acknowledges_cdrom =
        offset == 0 && (value & (1u << INTERRUPTS_IRQ_CDROM)) == 0;
    interrupts_write(&machine->interrupts, offset, value, width);

    // The controller firmware clears I_STAT before waiting for the next request.
    // Completing the transfer here re-raises the request after the clear.
    if (acknowledges_controller && sio0_complete_at_ack(&machine->sio0)) {
        interrupts_raise(&machine->interrupts, INTERRUPTS_IRQ_CONTROLLER);
    }

    // IRQ2 is a level from HINTSTS. The kernel acknowledges I_STAT before it
    // clears the cause through HCLRCTL, so re-latch while the line is high.
    if (acknowledges_cdrom && cdrom_irq_level(&machine->cdrom)) {
        interrupts_raise(&machine->interrupts, INTERRUPTS_IRQ_CDROM);
    }
}

static u32 machine_spu_read(void* ctx, u32 offset, u32 width) {
    return spu_read((Spu*)ctx, offset, width);
}

static void machine_spu_write(void* ctx, u32 offset, u32 value, u32 width) {
    spu_write((Spu*)ctx, offset, value, width);
}

static u32 machine_dma_read(void* ctx, u32 offset, u32 width) {
    Machine* machine = (Machine*)ctx;
    return dma_read(&machine->dma, offset, width);
}

static void machine_dma_write(void* ctx, u32 offset, u32 value, u32 width) {
    Machine* machine = (Machine*)ctx;
    if (dma_write(&machine->dma, offset, value, width)) {
        interrupts_raise(&machine->interrupts, INTERRUPTS_IRQ_DMA);
    }
}

Machine* machine_create(Arena* persistent, MachineConfig const& config) {
    CHECK(persistent);

    Machine* machine = push_struct(persistent, Machine);
    machine->persistent = persistent;

    u8* ram = push_array(persistent, u8, BUS_RAM_SIZE);
    u8* bios_ram = push_array(persistent, u8, BUS_BIOS_SIZE);
    u8* scratch = push_array(persistent, u8, BUS_SCRATCH_SIZE);
    u16* vram = push_array(persistent, u16, GPU_VRAM_PIXELS);
    u8* card_data = push_array(persistent, u8, MEMORY_CARD_SIZE);
    u8* spu_ram = push_array(persistent, u8, SPU_RAM_SIZE);

    if (config.bios && config.bios_len > 0) {
        iz copy_len = config.bios_len < (iz)BUS_BIOS_SIZE ? config.bios_len : (iz)BUS_BIOS_SIZE;
        mem_copy(bios_ram, config.bios, copy_len);
    }
    memory_card_format(card_data);

    bus_init(&machine->bus, persistent, ram, bios_ram, scratch);
    gpu_init(&machine->gpu, vram);
    CHECK(bus_register(&machine->bus, 0x1F801810, 0x8, machine_gpu_read, machine_gpu_write,
                       &machine->gpu, RegionKind::OnDie));
    CHECK(bus_register(&machine->bus, INTERRUPTS_BASE, INTERRUPTS_SIZE, machine_interrupts_read,
                       machine_interrupts_write, machine, RegionKind::OnDie));
    CHECK(bus_register(&machine->bus, DMA_BASE, DMA_SIZE, machine_dma_read, machine_dma_write,
                       machine, RegionKind::OnDie));
    // Registered before the shared 0x1F801000 block so its 16-bit bus rules win
    // over that block's 32-bit lane dispatch. ps1_docs/spu/…
    CHECK(bus_register(&machine->bus, SPU_BASE, SPU_SIZE, machine_spu_read, machine_spu_write,
                       &machine->spu, RegionKind::Sbus16));
    CHECK(bus_register(&machine->bus, 0x1F801000, 0x1000, machine_io_read, machine_io_write,
                       machine, RegionKind::OnDie));
    CHECK(bus_register(&machine->bus, 0x1F802000, 0x2000, machine_dummy_read, machine_dummy_write,
                       nullptr, RegionKind::OnDie));
    CHECK(bus_register(&machine->bus, 0x1F000000, 0x800000, machine_dummy_read, machine_dummy_write,
                       nullptr, RegionKind::OnDie));
    CHECK(bus_register(&machine->bus, 0x1FA00000, 0x200000, machine_dummy_read, machine_dummy_write,
                       nullptr, RegionKind::OnDie));
    interrupts_reset(&machine->interrupts);
    dma_reset(&machine->dma);
    timers_reset(&machine->timers);
    machine->timer_irq_levels = 0;
    sio0_reset(&machine->sio0);
    machine->sio0.pad_input = config.pad_input;
    machine->sio0.pad_input_ctx = config.pad_input_ctx;
    machine->sio0.port[0].pad.present = true;
    machine->sio0.port[0].pad.buttons = PAD_BUTTONS_RELEASED;
    machine->sio0.port[0].card.data = card_data;
    machine->sio0.port[0].card.flag = 0x08;
    cdrom_init(&machine->cdrom, config.disc);
    machine->cdrom.trace = config.trace_cd;
    spu_init(&machine->spu, spu_ram, config.audio_sink);
    cpu_reset(&machine->cpu);
    interrupts_update_cpu(&machine->interrupts, &machine->cpu);
    return machine;
}

void machine_reset(Machine* machine) {
    CHECK(machine);
    bus_reset(&machine->bus);
    interrupts_reset(&machine->interrupts);
    dma_reset(&machine->dma);
    timers_reset(&machine->timers);
    machine->timer_irq_levels = 0;
    machine->device_cycles = 0;
    machine->device_hblank_ticks = 0;
    sio0_reset(&machine->sio0);
    cdrom_reset(&machine->cdrom);
    cpu_reset(&machine->cpu);
    gpu_reset(&machine->gpu);
    spu_reset(&machine->spu);
    mem_zero(machine->bus.ram, BUS_RAM_SIZE);
    mem_zero(machine->bus.scratch, BUS_SCRATCH_SIZE);
    mem_zero(machine->io_regs, (iz)sizeof(machine->io_regs));
    interrupts_update_cpu(&machine->interrupts, &machine->cpu);
}

// Timer sources are level lines; raise the CPU interrupt on a 0->1 transition.
static void raise_timer_interrupts(Machine* machine, u32 cycles, u32 hblank_ticks) {
    u32 timer_levels = timers_step(&machine->timers, cycles, hblank_ticks);
    u32 timer_rising = timer_levels & ~machine->timer_irq_levels;
    machine->timer_irq_levels = timer_levels;

    if (timer_rising & (1u << 0)) {
        interrupts_raise(&machine->interrupts, INTERRUPTS_IRQ_TIMER0);
    }
    if (timer_rising & (1u << 1)) {
        interrupts_raise(&machine->interrupts, INTERRUPTS_IRQ_TIMER1);
    }
    if (timer_rising & (1u << 2)) {
        interrupts_raise(&machine->interrupts, INTERRUPTS_IRQ_TIMER2);
    }
}

// GP0(1Fh) is a latched request line: raise on assertion, clear on release.
static void sync_gpu_irq(Machine* machine) {
    if (machine->gpu.irq_request && !machine->gpu.irq_line) {
        machine->gpu.irq_line = true;
        interrupts_raise(&machine->interrupts, INTERRUPTS_IRQ_GPU);
    } else if (!machine->gpu.irq_request && machine->gpu.irq_line) {
        machine->gpu.irq_line = false;
        interrupts_clear(&machine->interrupts, INTERRUPTS_IRQ_GPU);
    }
}

// CD-ROM interrupt source 2 is a level: (HINTSTS & HINTMSK) != 0.
static void sync_cdrom_irq(Machine* machine) {
    bool level = cdrom_irq_level(&machine->cdrom);
    if (level && !machine->cdrom.irq_line) {
        machine->cdrom.irq_line = true;
        if (machine->cdrom.trace) {
            std::println(stderr, "[cd] irq2 raise (hintsts {:02x} mask {:02x})",
                         machine->cdrom.cause, machine->cdrom.hintmsk);
        }
        interrupts_raise(&machine->interrupts, INTERRUPTS_IRQ_CDROM);
    } else if (!level && machine->cdrom.irq_line) {
        machine->cdrom.irq_line = false;
        if (machine->cdrom.trace) {
            std::println(stderr, "[cd] irq2 clear");
        }
        interrupts_clear(&machine->interrupts, INTERRUPTS_IRQ_CDROM);
    }
}

u32 machine_step(Machine* machine) {
    CHECK(machine);

    u32 cycles = cpu_step(&machine->cpu, &machine->bus);

    // DMA starts are visible on the instruction that requests them.
    dma_run_pending(machine);

    u32 hblank_before = machine->gpu.hblank_count;
    if (gpu_step(&machine->gpu, cycles)) {
        interrupts_raise(&machine->interrupts, INTERRUPTS_IRQ_VBLANK);
        spu_flush(&machine->spu);
    }
    u32 hblank_ticks = machine->gpu.hblank_count - hblank_before;

    // The three timer state machines are the expensive part of the per-step
    // fan-out, so they advance on the batch boundary with the cycles and hblank
    // events they are owed. Every other device stays on instruction time, which
    // keeps command handshakes and IRQ edges exact.
    machine->device_cycles += cycles;
    machine->device_hblank_ticks += hblank_ticks;
    if (machine->device_cycles >= MACHINE_DEVICE_BATCH_CYCLES) {
        u32 batch = machine->device_cycles;
        u32 batch_hblank_ticks = machine->device_hblank_ticks;
        machine->device_cycles = 0;
        machine->device_hblank_ticks = 0;
        raise_timer_interrupts(machine, batch, batch_hblank_ticks);
    }

    sync_gpu_irq(machine);
    if (sio0_step(&machine->sio0, cycles)) {
        interrupts_raise(&machine->interrupts, INTERRUPTS_IRQ_CONTROLLER);
    }
    dma_tick(machine, cycles);
    spu_step(&machine->spu, cycles);
    cdrom_step(&machine->cdrom, cycles);
    sync_cdrom_irq(machine);
    interrupts_update_cpu(&machine->interrupts, &machine->cpu);
    return cycles;
}
