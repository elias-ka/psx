#include "sideload.h"

#include "machine.h"

#include <cstring>

static u32 read_u32le(char const* p) {
    return (u32)(u8)p[0] | ((u32)(u8)p[1] << 8) | ((u32)(u8)p[2] << 16) | ((u32)(u8)p[3] << 24);
}

bool sideload_at_hook(u32 pc) { return pc == SIDELOAD_HOOK_PC; }

bool psx_exe_load(Machine* machine, Str exe_data, PsxExe* out) {
    constexpr iz HEADER_SIZE = 0x800;
    if (exe_data.len < HEADER_SIZE) {
        return false;
    }
    if (std::memcmp(exe_data.data, "PS-X EXE", 8) != 0) {
        return false;
    }

    u32 entry = read_u32le(exe_data.data + 0x10);
    u32 gp = read_u32le(exe_data.data + 0x14);
    u32 load_address = read_u32le(exe_data.data + 0x18);
    u32 size = read_u32le(exe_data.data + 0x1C);
    u32 sp_base = read_u32le(exe_data.data + 0x30);
    u32 sp_offset = read_u32le(exe_data.data + 0x34);

    u32 physical = load_address & 0x1FFFFFFF;
    if (physical >= BUS_RAM_SIZE || size > BUS_RAM_SIZE - physical) {
        return false;
    }
    // In window mode the copy target is guest-window memory: past the active
    // mirror window those pages are guards, and copying would fault the host.
    // Reject instead; the arena fallback buffer is writable to full RAM size.
    if (machine->bus.window != nullptr &&
        (physical >= machine->bus.ram_mirror_size || size > machine->bus.ram_mirror_size - physical)) {
        return false;
    }
    if (exe_data.len < HEADER_SIZE + (iz)size) {
        return false;
    }

    mem_copy(machine->bus.ram + physical, exe_data.data + HEADER_SIZE, (iz)size);
    // A host-side copy bypasses the guest flush contract; invalidate cached
    // blocks that may cover the loaded range.
    machine->bus.code_generation++;

    Cpu* cpu = &machine->cpu;
    cpu->gpr[28] = gp;
    u32 sp = sp_base != 0 ? sp_base + sp_offset : 0x801FFFF0u;
    cpu->gpr[29] = sp;
    cpu->gpr[30] = sp;
    cpu->gpr[0] = 0;
    cpu->pc = entry;
    cpu->next_pc = entry + 4;
    cpu->current_pc = entry;
    cpu->in_delay_slot = false;
    cpu->delay_next = false;
    cpu->pending_load.valid = false;
    cpu->previous_load.valid = false;

    out->entry = entry;
    out->gp = gp;
    out->load_address = load_address;
    out->size = size;
    out->sp_base = sp_base;
    out->sp_offset = sp_offset;
    // The BIOS would have set the region's video standard before the shell; the
    // sideload bypasses it, so apply it here before the game's first
    // instruction. A later GP1(08) write still wins.
    gpu_apply_region(&machine->gpu, machine->region);
    return true;
}
