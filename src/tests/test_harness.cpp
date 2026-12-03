#include "test_harness.h"

#include "machine.h"
#include "runner.h"
#include "sideload.h"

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

        Str fields[8];
        iz count = split_fields(text, fields, (iz)countof(fields));
        if (count < 3 || count > 4) {
            return false;
        }

        TestEntry entry{
            .name = fields[0],
            .exe_path = fields[1],
            .log_path = fields[2],
            .completion_marker = count >= 4 ? fields[3] : HARNESS_DEFAULT_MARKER,
        };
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

bool harness_boot_bios(TestHarness* harness) {
    Machine* machine = harness->machine;
    if (sideload_at_hook(machine->cpu.pc)) {
        return true;
    }

    u64 start = machine->cpu.cycles_total;
    while (machine->cpu.cycles_total - start < harness->cycle_budget) {
        u64 remaining = harness->cycle_budget - (machine->cpu.cycles_total - start);
        machine_run(machine, remaining, false);
        tty_poll_bios(&harness->tty, &machine->cpu);
        if (sideload_at_hook(machine->cpu.pc)) {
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
