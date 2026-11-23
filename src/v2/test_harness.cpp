#include "test_harness.h"

#include "machine.h"

#include <cstring>

static u32 read_u32le(u8 const* p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

Str path_dir(Str path) {
    iz i = path.len;
    while (i > 0 && path.data[i - 1] != '/' && path.data[i - 1] != '\\') {
        i--;
    }
    if (i > 0) {
        i--;
    }
    return str_take_head(path, i);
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
        entry.completion_marker = HARNESS_DEFAULT_MARKER;

        // Optional fourth field overrides the completion marker.
        Cut third = str_cut(second.tail, '|');
        if (third.ok) {
            entry.log_path = str_trim(third.head);
            entry.completion_marker = str_trim(third.tail);
        } else {
            entry.log_path = str_trim(second.tail);
        }
        if (!entry.name.len || !entry.exe_path.len || !entry.log_path.len ||
            !entry.completion_marker.len) {
            return false;
        }
        if (manifest->count >= HARNESS_MANIFEST_ENTRIES) {
            return false;
        }
        manifest->entries[manifest->count++] = entry;
    }
    return true;
}

// The BIOS boot sequence lands here before the shell hands off; the emulator
// sideloads the PS-EXE at this point. This matches the v1 sideload hook.
static constexpr u32 SIDELOAD_HOOK = 0x80030000;

bool harness_at_sideload_hook(u32 pc) { return pc == SIDELOAD_HOOK; }

bool harness_boot_bios(TestHarness* harness) {
    Machine* machine = harness->machine;
    if (harness_at_sideload_hook(machine->cpu.pc)) {
        return true;
    }

    u64 start = machine->cpu.cycles_total;
    while (machine->cpu.cycles_total - start < harness->cycle_budget) {
        u64 remaining = harness->cycle_budget - (machine->cpu.cycles_total - start);
        machine_run(machine, remaining, false);
        tty_poll_bios(&harness->tty, &machine->cpu);
        if (harness_at_sideload_hook(machine->cpu.pc)) {
            return true;
        }
        // The scheduled run stops before an observation PC. After the poller
        // has seen it, let the next run execute that instruction.
        if (machine_watch_contains(machine, machine->cpu.pc)) {
            machine_ack_watch(machine);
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

        // '!' marks a forbidden line; '%' escapes a required line's prefix.
        bool required = true;
        if (text.data[0] == '!') {
            required = false;
            text = str_trim_left(str_cut_head(text, 1));
        } else if (text.data[0] == '%') {
            text = str_trim_left(str_cut_head(text, 1));
        }
        if (text.len == 0) {
            continue;
        }

        bool found = str_contains(actual, text);
        if (found != required) {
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
    Str marker = entry->completion_marker;
    harness->completion_cursor = 0;
    u64 start = harness->machine->cpu.cycles_total;
    while (harness->machine->cpu.cycles_total - start < harness->cycle_budget) {
        u64 remaining = harness->cycle_budget - (harness->machine->cpu.cycles_total - start);
        machine_run(harness->machine, remaining, false);
        tty_poll_bios(&harness->tty, &harness->machine->cpu);
        if (tty_contains_from(&harness->tty, marker, &harness->completion_cursor)) {
            done = true;
            break;
        }
        if (machine_watch_contains(harness->machine, harness->machine->cpu.pc)) {
            machine_ack_watch(harness->machine);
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
