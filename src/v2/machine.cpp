#include "machine.h"

static u32 machine_io_read(void* ctx, u32 offset, u32 width) {
    Machine* machine = (Machine*)ctx;
    u32 p = offset & 0xFFFu;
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
    if (p >= 0x100 && p < 0x100 + TIMERS_SIZE) {
        timers_write(&machine->timers, p - 0x100, value, width);
        return;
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
    return interrupts_read((Interrupts*)ctx, offset, width);
}

static void machine_interrupts_write(void* ctx, u32 offset, u32 value, u32 width) {
    interrupts_write((Interrupts*)ctx, offset, value, width);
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

Machine* machine_create(Arena* persistent, Arena* frame_scratch, u8 const* bios, iz bios_len) {
    CHECK(persistent);
    CHECK(frame_scratch);

    Machine* machine = push_struct(persistent, Machine);
    machine->persistent = persistent;
    machine->frame_scratch = frame_scratch;

    u8* ram = push_array(persistent, u8, BUS_RAM_SIZE);
    u8* bios_ram = push_array(persistent, u8, BUS_BIOS_SIZE);
    u8* scratch = push_array(persistent, u8, BUS_SCRATCH_SIZE);
    u16* vram = push_array(persistent, u16, GPU_VRAM_PIXELS);

    if (bios && bios_len > 0) {
        iz copy_len = bios_len < (iz)BUS_BIOS_SIZE ? bios_len : (iz)BUS_BIOS_SIZE;
        mem_copy(bios_ram, bios, copy_len);
    }

    bus_init(&machine->bus, persistent, ram, bios_ram, scratch);
    gpu_init(&machine->gpu, vram);
    CHECK(bus_register(&machine->bus, 0x1F801810, 0x8, machine_gpu_read, machine_gpu_write,
                       &machine->gpu, RegionKind::OnDie));
    CHECK(bus_register(&machine->bus, INTERRUPTS_BASE, INTERRUPTS_SIZE, machine_interrupts_read,
                       machine_interrupts_write, &machine->interrupts, RegionKind::OnDie));
    CHECK(bus_register(&machine->bus, DMA_BASE, DMA_SIZE, machine_dma_read, machine_dma_write,
                       machine, RegionKind::OnDie));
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
    cpu_reset(&machine->cpu);
    gpu_reset(&machine->gpu);
    mem_zero(machine->bus.ram, BUS_RAM_SIZE);
    mem_zero(machine->bus.scratch, BUS_SCRATCH_SIZE);
    mem_zero(machine->io_regs, (iz)sizeof(machine->io_regs));
    interrupts_update_cpu(&machine->interrupts, &machine->cpu);
}

void machine_frame_begin(Machine* machine) {
    CHECK(machine);
    arena_clear(machine->frame_scratch);
}

u32 machine_step(Machine* machine) {
    CHECK(machine);

    u32 retired = cpu_step(&machine->cpu, &machine->bus);
    dma_run_pending(machine);
    u32 hblank_before = machine->gpu.hblank_count;
    if (gpu_step(&machine->gpu, MACHINE_CPU_CYCLES_PER_STEP)) {
        interrupts_raise(&machine->interrupts, INTERRUPTS_IRQ_VBLANK);
    }
    u32 hblank_ticks = machine->gpu.hblank_count - hblank_before;

    u32 timer_levels = timers_step(&machine->timers, MACHINE_CPU_CYCLES_PER_STEP, hblank_ticks);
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
    if (machine->gpu.irq_request && !machine->gpu.irq_line) {
        machine->gpu.irq_line = true;
        interrupts_raise(&machine->interrupts, INTERRUPTS_IRQ_GPU);
    } else if (!machine->gpu.irq_request && machine->gpu.irq_line) {
        machine->gpu.irq_line = false;
        interrupts_clear(&machine->interrupts, INTERRUPTS_IRQ_GPU);
    }
    dma_tick(machine);
    interrupts_update_cpu(&machine->interrupts, &machine->cpu);
    return retired;
}

void machine_run_frame(Machine* machine) {
    CHECK(machine);
    machine->gpu.frame_ready = false;
    machine_frame_begin(machine);
    while (!machine->gpu.frame_ready) {
        machine_step(machine);
    }
}
