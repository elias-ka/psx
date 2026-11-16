#pragma once

#include "base.h"
#include "tty.h"

struct Machine;

inline constexpr u32 HARNESS_BIOS_HOOK = 0x80030000;
inline constexpr u32 HARNESS_DEFAULT_BUDGET = 8'000'000;
inline constexpr iz HARNESS_MANIFEST_ENTRIES = 64;

struct PsxExe {
    u32 entry;
    u32 gp;
    u32 load_address;
    u32 size;
    u32 sp_base;
    u32 sp_offset;
};

struct TestEntry {
    Str name;
    Str exe_path;
    Str log_path;
};

struct TestManifest {
    TestEntry entries[HARNESS_MANIFEST_ENTRIES];
    iz count;
};

struct TestResult {
    bool passed;
    bool load_error;
    bool boot_error;
    bool timeout;
    bool output_mismatch;
};

struct TestHarness {
    Arena* arena;
    Machine* machine;
    Tty tty;
    u32 instruction_budget;
};

bool psx_exe_load(Machine* machine, Str exe_data, PsxExe* out);
bool manifest_load(TestManifest* manifest, Str manifest_data);

// Directory portion of a path, without the trailing separator.
Str path_dir(Str path);

bool harness_boot_bios(TestHarness* harness);
bool harness_check_output(Tty* tty, Str expected, Str* mismatch);
TestResult harness_run_test(TestHarness* harness, TestEntry const* entry);
