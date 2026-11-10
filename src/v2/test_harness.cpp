#include "test_harness.h"

static u32 read_u32le(u8 const* p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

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
    if (exe_data.len < HEADER_SIZE + (iz)size) {
        return false;
    }

    mem_copy(machine->bus.ram + physical, exe_data.data + HEADER_SIZE, (iz)size);
    bus_flush_write_queue(&machine->bus);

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
    return true;
}

bool manifest_load(TestManifest* manifest, Str manifest_data) {
    manifest->count = 0;
    Str rest = manifest_data;
    while (rest.len > 0) {
        Cut line = str_cut(rest, '\n');
        rest = line.tail;

        Str text = str_trim(line.head);
        if (text.len == 0 || text.data[0] == '#') {
            continue;
        }

        Cut first = str_cut(text, '|');
        if (!first.ok) {
            return false;
        }
        Cut second = str_cut(first.tail, '|');
        if (!second.ok) {
            return false;
        }

        TestEntry entry{};
        entry.name = str_trim(first.head);
        entry.exe_path = str_trim(second.head);
        entry.log_path = str_trim(second.tail);
        if (!entry.name.len || !entry.exe_path.len || !entry.log_path.len) {
            return false;
        }
        if (manifest->count >= HARNESS_MANIFEST_ENTRIES) {
            return false;
        }
        manifest->entries[manifest->count++] = entry;
    }
    return true;
}

bool manifest_validate(TestManifest* manifest) {
    for (iz i = 0; i < manifest->count; i++) {
        TestEntry* entry = &manifest->entries[i];
        if (!file_exists(entry->exe_path) || !file_exists(entry->log_path)) {
            return false;
        }
    }
    return true;
}

bool harness_boot_bios(TestHarness* harness) {
    Machine* machine = harness->machine;
    if (machine->cpu.pc == HARNESS_BIOS_HOOK) {
        return true;
    }

    for (u32 i = 0; i < harness->instruction_budget; i++) {
        machine_step(machine);
        tty_poll_bios(&harness->tty, &machine->cpu);
        if (machine->cpu.pc == HARNESS_BIOS_HOOK) {
            return true;
        }
    }
    return false;
}

bool harness_check_output(Tty* tty, Str expected, Str* mismatch) {
    if (tty->overflow) {
        return false;
    }

    Str actual = tty_str(tty);
    Str rest = expected;
    while (rest.len > 0) {
        Cut line = str_cut(rest, '\n');
        rest = line.tail;
        Str text = str_trim(line.head);
        if (text.len == 0 || text.data[0] == '#') {
            continue;
        }
        if (text.data[0] == '%') {
            text = str_trim_left(str_cut_head(text, 1));
        }
        if (text.len == 0) {
            continue;
        }
        if (!str_contains(actual, text)) {
            *mismatch = text;
            return false;
        }
    }
    return true;
}

TestResult harness_run_test(TestHarness* harness, TestEntry const* entry) {
    TestResult result{};
    tty_reset(&harness->tty);
    machine_reset(harness->machine);

    if (!harness_boot_bios(harness)) {
        result.boot_error = true;
        return result;
    }

    Str exe_data;
    if (!file_read(harness->arena, entry->exe_path, &exe_data)) {
        result.load_error = true;
        return result;
    }

    PsxExe exe;
    if (!psx_exe_load(harness->machine, exe_data, &exe)) {
        result.load_error = true;
        return result;
    }

    bool done = false;
    for (u32 i = 0; i < harness->instruction_budget; i++) {
        machine_step(harness->machine);
        tty_poll_bios(&harness->tty, &harness->machine->cpu);
        if (tty_contains(&harness->tty, "Done.")) {
            done = true;
            break;
        }
    }
    if (!done) {
        result.timeout = true;
        return result;
    }

    Str expected;
    if (!file_read(harness->arena, entry->log_path, &expected)) {
        result.load_error = true;
        return result;
    }

    Str mismatch;
    if (!harness_check_output(&harness->tty, expected, &mismatch)) {
        result.output_mismatch = true;
        return result;
    }

    result.passed = true;
    return result;
}
