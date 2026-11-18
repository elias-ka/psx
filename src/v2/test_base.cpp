#include "base.h"
#include "disc.h"
#include "machine.h"

#include <cstdio>
#include <cstdlib>
#include <print>

static void check(bool condition, char const* message) {
    if (!condition) {
        std::println(stderr, "FAIL: {}", message);
        std::abort();
    }
}

static void test_str() {
    Str s = "hello world";
    check(s.len == 11, "literal length");
    check(s == "hello world", "equality");
    check(s != "hello", "inequality");
    check(str_starts_with(s, "hello"), "starts_with");
    check(str_ends_with(s, "world"), "ends_with");
    check(str_find(s, "lo wo") == 3, "find");
    check(str_find(s, "nope") == -1, "find missing");
    check(str_find("", "") == 0, "find empty");
    check(str_contains(s, "world"), "contains");

    Str trimmed = str_trim("  \t hi \r\n");
    check(trimmed == "hi", "trim");

    Cut c = str_cut("a=b", '=');
    check(c.ok && c.head == "a" && c.tail == "b", "cut");
    Cut no_cut = str_cut("abc", '=');
    check(!no_cut.ok && no_cut.head == "abc" && no_cut.tail == "", "cut missing");

    check(str_equal_fold("HeLLo", "hello"), "case-folded equality");
    check(!str_equal_fold("hello", "hell"), "case-folded length");
    check(str_compare("a", "b") < 0, "compare less");
    check(str_compare("abc", "abc") == 0, "compare equal");
    check(str_compare("abcd", "abc") > 0, "compare greater");

    check(str_from_cstr(nullptr).len == 0, "null cstr");
    check(str_from_cstr("abc") == "abc", "cstr length");
}

static void test_arena() {
    Arena* a = arena_create(8 << 20, 64 << 10);
    check(a != nullptr, "arena create");
    check(a->cap >= (8 << 20) - ARENA_HEADER_OFFSET, "arena capacity");
    check(arena_pos(a) == 0, "initial position");

    u8* aligned = (u8*)arena_push(a, 1, 64);
    check(((uz)aligned & 63) == 0, "pointer alignment");
    check(arena_pos(a) >= 1, "position after push");

    u32* values = push_array(a, u32, 1024);
    for (iz i = 0; i < 1024; i++) {
        check(values[i] == 0, "zeroed array");
    }
    for (iz i = 0; i < 1024; i++) {
        values[i] = (u32)i;
    }
    for (iz i = 0; i < 1024; i++) {
        check(values[i] == (u32)i, "array write");
    }

    // Force several commit grains.
    iz big_len = 1 << 20;
    u8* big = push_bytes(a, big_len);
    check(big != nullptr, "large push");
    mem_set(big, 0xAB, big_len);
    check(big[0] == 0xAB && big[big_len - 1] == 0xAB, "committed memory writable");
    check(a->committed <= a->cap, "committed capacity");

    iz pos = arena_pos(a);
    {
        ScratchGuard guard{a};
        push_array(a, u64, 4096);
        check(arena_pos(a) > pos, "scratch allocation");
    }
    check(arena_pos(a) == pos, "scratch restore");

    Str cloned = str_clone(a, "cloned");
    check(cloned == "cloned", "clone");

    Str joined = str_join(a, "dir", "file");
    check(joined == "dir/file", "join");

    Str concatenated = str_concat(a, "foo", "bar");
    check(concatenated == "foobar", "concat");

    char* cstr = str_to_cstr(a, "abc");
    check(cstr[0] == 'a' && cstr[2] == 'c' && cstr[3] == 0, "to cstr");

    arena_clear(a);
    check(arena_pos(a) == 0, "clear");

    // Small reservation clamps to at least two pages.
    Arena* small = arena_create(0);
    check(small->cap > 0, "small arena");
    u8* small_bytes = push_bytes(small, 4096);
    mem_set(small_bytes, 0x5A, 4096);
    check(small_bytes[4095] == 0x5A, "small arena write");
    arena_destroy(small);

    // Commit grains need not be powers of two.
    iz page = os_page_size();
    Arena* odd_grain = arena_create(1 << 20, page * 3);
    u8* odd_bytes = push_bytes(odd_grain, page * 4);
    mem_set(odd_bytes, 0x3C, page * 4);
    check(odd_bytes[page * 4 - 1] == 0x3C, "non-power-of-two grain");
    arena_destroy(odd_grain);

    arena_destroy(a);
}

static void test_bus_cycles() {
    Arena* arena = arena_create(64 << 20);
    Machine* machine = machine_create(arena, MachineConfig{});

    check(bus_data_cycles(&machine->bus, 0x00100000) == 7, "ram data cycles");
    check(bus_data_cycles(&machine->bus, 0x80100000) == 7, "kseg0 ram data cycles");
    check(bus_data_cycles(&machine->bus, 0xA0100000) == 7, "kseg1 ram data cycles");
    check(bus_data_cycles(&machine->bus, 0x1F800000) == 1, "scratchpad data cycles");
    check(bus_data_cycles(&machine->bus, 0x1F801070) == 5, "on-die data cycles");
    check(bus_data_cycles(&machine->bus, 0xBFC00000) == 27, "bios data cycles");
    check(bus_fetch_cycles(&machine->bus, 0x00100000) == 1, "cached fetch cycles");
    check(bus_fetch_cycles(&machine->bus, 0x80100000) == 1, "kseg0 fetch cycles");
    check(bus_fetch_cycles(&machine->bus, 0xA0100000) == 7, "kseg1 ram fetch cycles");
    check(bus_fetch_cycles(&machine->bus, 0xBFC00000) == 27, "bios fetch cycles");
    check(bus_is_cached(0x00100000) && bus_is_cached(0x80100000) &&
              !bus_is_cached(0xA0100000) && !bus_is_cached(0xBFC00000),
          "cached region predicate");

    bus_write32(&machine->bus, 0x1F801020, 0x0000132C);
    check(bus_data_cycles(&machine->bus, 0xBFC00000) == 33, "bios slow access cost");
    bus_write32(&machine->bus, 0x1F801020, 0x00031125);
    check(bus_data_cycles(&machine->bus, 0xBFC00000) == 27, "bios fast access cost");

    arena_destroy(arena);
}

static u32 run_one_instruction(Machine* machine, u32 pc, u32 instruction) {
    bus_write32(&machine->bus, pc, instruction);
    Cpu* cpu = &machine->cpu;
    cpu->pc = pc;
    cpu->next_pc = pc + 4;
    cpu->current_pc = pc;
    cpu->in_delay_slot = false;
    cpu->delay_next = false;
    cpu->pending_load.valid = false;
    cpu->previous_load.valid = false;
    cpu->exception_taken = false;
    return cpu_step(cpu, &machine->bus);
}

static void test_cpu_cycles() {
    Arena* arena = arena_create(64 << 20);
    Machine* machine = machine_create(arena, MachineConfig{});
    Cpu* cpu = &machine->cpu;

    check(run_one_instruction(machine, 0x00100000, 0) == 1, "cached nop cycles");

    cpu->gpr[4] = 0x00100000;
    check(run_one_instruction(machine, 0x00100010, 0x8C820000) == 7, "ram load cycles");

    cpu->gpr[4] = 0x1F800000;
    check(run_one_instruction(machine, 0x00100010, 0x8C820000) == 1, "scratchpad load cycles");

    cpu->gpr[4] = 0x1F801070;
    check(run_one_instruction(machine, 0x00100010, 0x8C820000) == 5, "on-die load cycles");

    cpu->gpr[4] = 0x00100000;
    cpu->gpr[2] = 0x12345678;
    check(run_one_instruction(machine, 0x00100010, 0xAC820000) == 1, "store cycles");

    check(run_one_instruction(machine, 0xBFC00000, 0) == 27, "bios fetch cycles");

    arena_destroy(arena);
}

static void test_machine_cycles() {
    Arena* arena = arena_create(64 << 20);
    Machine* machine = machine_create(arena, MachineConfig{});
    machine->cpu.pc = 0x00100000;
    machine->cpu.next_pc = 0x00100004;
    machine->cpu.current_pc = 0x00100000;
    machine->gpu.frame_ready = false;

    u64 total = 0;
    u32 steps = 0;
    while (!machine->gpu.frame_ready && steps++ < 1'000'000) {
        total += machine_step(machine);
    }

    check(machine->gpu.frame_ready, "ntsc field completes");
    u64 expected =
        ((u64)GPU_NTSC_FIELD_LINES * (u64)GPU_NTSC_LINE_HALF_CYCLES + 1u) / 2u;
    check(total == expected, "machine cycles match the ntsc field");

    arena_destroy(arena);
}

static u32 mult_then_read(Machine* machine, u32 rs, u32 mult_instruction, u32 read_instruction) {
    Cpu* cpu = &machine->cpu;
    cpu->cycles_total = 0;
    cpu->muldiv_ready = 0;
    cpu->gpr[4] = rs;
    cpu->gpr[5] = 3;
    run_one_instruction(machine, 0x00100200, mult_instruction);
    return run_one_instruction(machine, 0x00100204, read_instruction);
}

static void test_muldiv_cycles() {
    Arena* arena = arena_create(64 << 20);
    Machine* machine = machine_create(arena, MachineConfig{});
    Cpu* cpu = &machine->cpu;

    check(mult_then_read(machine, 1, 0x00850018, 0x00001012) == 7, "fast mult stall");
    check(mult_then_read(machine, 0x1000, 0x00850018, 0x00001012) == 10, "medium mult stall");
    check(mult_then_read(machine, 0x100000, 0x00850018, 0x00001012) == 14, "slow mult stall");
    check(mult_then_read(machine, 0x100000, 0x00850019, 0x00001012) == 14, "slow multu stall");
    check(mult_then_read(machine, 1, 0x0085001A, 0x00001010) == 37, "div stall");
    check(mult_then_read(machine, 1, 0x0085001B, 0x00001010) == 37, "divu stall");

    cpu->cycles_total = 0;
    cpu->muldiv_ready = 0;
    cpu->gpr[4] = 0x100000;
    cpu->gpr[5] = 3;
    run_one_instruction(machine, 0x00100200, 0x00850018);
    cpu->gpr[4] = 1;
    run_one_instruction(machine, 0x00100200, 0x00850018);
    check(run_one_instruction(machine, 0x00100204, 0x00001012) == 7,
          "new multiply replaces the pending one");

    cpu->cycles_total = 0;
    cpu->muldiv_ready = 0;
    cpu->gpr[4] = 0x100000;
    run_one_instruction(machine, 0x00100200, 0x00850018);
    run_one_instruction(machine, 0x00100200, 0x00800011); // mthi $4
    check(run_one_instruction(machine, 0x00100204, 0x00001012) == 1,
          "mthi aborts the pending multiply");

    arena_destroy(arena);
}

static void test_gte_cycles() {
    Arena* arena = arena_create(64 << 20);
    Machine* machine = machine_create(arena, MachineConfig{});
    Cpu* cpu = &machine->cpu;

    cpu->cop0[COP0_SR] = SR_CU2;
    check(run_one_instruction(machine, 0x00100300, 0x4A000001) == 16, "rtps cycles");
    check(run_one_instruction(machine, 0x00100300, 0x4A000006) == 9, "nclip cycles");
    check(run_one_instruction(machine, 0x00100300, 0x4A000016) == 45, "ncdt cycles");
    cpu->cop0[COP0_SR] = 0;

    arena_destroy(arena);
}

static void test_load_completes_on_interrupt() {
    Arena* arena = arena_create(64 << 20);
    Machine* machine = machine_create(arena, MachineConfig{});
    Cpu* cpu = &machine->cpu;

    bus_write32(&machine->bus, 0x00100010, 0xDEADBEEFu);
    bus_write32(&machine->bus, 0x00100000, 0x8C820000u);  // lw v0, 0(a0)

    cpu->gpr[2] = 0x11111111u;
    cpu->gpr[4] = 0x00100010u;
    check(run_one_instruction(machine, 0x00100000, 0x8C820000u) == 7, "load cycles");
    check(cpu->gpr[2] == 0x11111111u, "load waits for its delay slot");

    // A pending interrupt between the load and its delay slot completes the load
    // while the handler runs. ps1_docs/cpu/cpuspecifications.md (Load Delay)
    cpu->cop0[COP0_SR] = SR_IEC | CAUSE_IP2;
    cpu->cop0[COP0_CAUSE] = CAUSE_IP2;
    cpu->pc = 0x00100004;
    cpu->next_pc = 0x00100008;
    cpu->current_pc = 0x00100004;
    cpu->in_delay_slot = false;
    cpu->delay_next = false;
    bus_write32(&machine->bus, 0x00100004, 0);
    cpu_step(cpu, &machine->bus);

    check(cpu->exception_taken, "interrupt taken before the delay slot");
    check(cpu->gpr[2] == 0xDEADBEEFu, "pending load completes before the handler");

    cpu->cop0[COP0_SR] = 0;
    cpu->cop0[COP0_CAUSE] = 0;
    arena_destroy(arena);
}

static void test_disc_msf() {
    check(disc_to_bcd(59) == 0x59, "bcd encode");
    check(disc_from_bcd(0x59) == 59, "bcd decode");
    check(disc_bcd_valid(0x59) && !disc_bcd_valid(0x5A) && !disc_bcd_valid(0xA9), "bcd validity");

    DiscMsf msf = disc_lba_to_msf(0);
    check(msf.minute == 0x00 && msf.second == 0x02 && msf.frame == 0x00, "lba 0 is 00:02:00");
    msf = disc_lba_to_msf(150);
    check(msf.minute == 0x00 && msf.second == 0x04 && msf.frame == 0x00, "lba 150 is 00:04:00");

    u32 lba = 123;
    check(disc_msf_to_lba({0x00, 0x02, 0x00}, &lba) && lba == 0, "00:02:00 is lba 0");
    check(disc_msf_to_lba({0x00, 0x04, 0x00}, &lba) && lba == 150, "00:04:00 is lba 150");
    check(!disc_msf_to_lba({0x00, 0x02, 0x0F}, &lba), "non-bcd frame rejected");
    check(!disc_msf_to_lba({0x00, 0x00, 0x00}, &lba), "before lead-in rejected");
}

static bool make_sized_file(char const* path, u32 size) {
    std::FILE* file = std::fopen(path, "wb");
    if (!file) {
        return false;
    }
    if (size > 0) {
        if (std::fseek(file, (long)size - 1, SEEK_SET) != 0 || std::fputc(0, file) == EOF) {
            std::fclose(file);
            return false;
        }
    }
    std::fclose(file);
    return true;
}

static void test_disc_cue() {
    char const* one_path = "psx2_cue_one.bin";
    char const* a_path = "psx2_cue_a.bin";
    char const* b_path = "psx2_cue_b.bin";
    char const* cue_path = "psx2_cue_test.cue";
    char const* iso_path = "psx2_cue_test.iso";
    check(make_sized_file(one_path, 80 * DISC_SECTOR_SIZE), "cue file one");
    check(make_sized_file(a_path, 50 * DISC_SECTOR_SIZE), "cue file a");
    check(make_sized_file(b_path, 200 * DISC_SECTOR_SIZE), "cue file b");
    check(make_sized_file(iso_path, 16 * DISC_USER_DATA_SIZE), "iso file");

    // Fourteen tracks in one file: track 1 data, the rest audio.
    char cue_text[4096];
    iz pos = std::snprintf(cue_text, sizeof(cue_text), "FILE \"%s\" BINARY\n", one_path);
    for (u32 i = 0; i < 14; i++) {
        pos += std::snprintf(cue_text + pos, sizeof(cue_text) - pos,
                             "  TRACK %02u %s\n    INDEX 01 00:00:%02u\n", i + 1,
                             i == 0 ? "MODE2/2352" : "AUDIO", i * 5);
    }

    std::FILE* cue_file = std::fopen(cue_path, "wb");
    check(cue_file != nullptr, "cue file create");
    check(std::fwrite(cue_text, 1, (uz)pos, cue_file) == (uz)pos, "cue file write");
    std::fclose(cue_file);

    Disc disc{};
    Str error;
    check(disc_load(&disc, str_from_cstr(cue_path), DiscRegion::America, &error),
          "cue loads through the file path");
    check(disc.present && disc.track_count == 14, "cue track count");
    check(disc.tracks[0].mode == DiscTrackMode::Mode2, "track 1 is data");
    check(disc.tracks[1].mode == DiscTrackMode::Audio, "track 2 is audio");
    check(disc.tracks[13].start_lba == 65, "last track start");
    check(disc.lead_out_lba == 80, "lead-out at the end of the file");
    disc_unload(&disc);

    // Two files: the second track starts after the first file plus its pregap.
    char multi[512];
    pos = std::snprintf(multi, sizeof(multi),
                        "FILE \"%s\" BINARY\n"
                        "  TRACK 01 MODE2/2352\n"
                        "    INDEX 01 00:00:00\n"
                        "FILE \"%s\" BINARY\n"
                        "  TRACK 02 AUDIO\n"
                        "    INDEX 00 00:00:00\n"
                        "    INDEX 01 00:02:00\n",
                        a_path, b_path);
    check(disc_parse_cue(&disc, str_from_cstr(multi), Str{}, DiscRegion::America, &error),
          "two-file cue parses");
    check(disc.track_count == 2, "two-file track count");
    check(disc.tracks[1].start_lba == 200, "second file starts after the first plus pregap");
    check(disc.tracks[1].file_offset == 150 * DISC_SECTOR_SIZE, "pregap offset in the second file");
    check(disc.lead_out_lba == 250, "two-file lead-out");
    disc_unload(&disc);

    // Unsupported track modes are rejected.
    Str bad = "FILE \"psx2_cue_one.bin\" BINARY\n  TRACK 01 MODE1/1024\n    INDEX 01 00:00:00\n";
    check(!disc_parse_cue(&disc, bad, Str{}, DiscRegion::America, &error), "bad mode rejected");
    check(error.len > 0, "bad mode sets a diagnostic");
    disc_unload(&disc);

    // A plain ISO is one Mode 2 data track.
    check(disc_load(&disc, str_from_cstr(iso_path), DiscRegion::America, &error), "iso loads");
    check(disc.track_count == 1 && disc.lead_out_lba == 16, "iso track and lead-out");
    check(disc.files[0].sector_size == DISC_USER_DATA_SIZE, "iso sector size");
    disc_unload(&disc);

    std::remove(one_path);
    std::remove(a_path);
    std::remove(b_path);
    std::remove(cue_path);
    std::remove(iso_path);
}

static void test_disc_sector() {
    u8 raw[DISC_SECTOR_SIZE];
    for (u32 i = 0; i < DISC_SECTOR_SIZE; i++) {
        raw[i] = (u8)i;
    }
    raw[15] = 2;
    raw[18] = 0x64; // audio + real-time submode, Form 2

    Disc disc{};
    disc.present = true;
    disc.file_count = 1;
    disc.files[0].map.data = raw;
    disc.files[0].map.size = DISC_SECTOR_SIZE;
    disc.files[0].sector_size = DISC_SECTOR_SIZE;
    disc.track_count = 1;
    disc.tracks[0].number = 1;
    disc.tracks[0].mode = DiscTrackMode::Mode2;
    disc.tracks[0].start_lba = 0;
    disc.tracks[0].end_lba = 1;
    disc.lead_out_lba = 1;

    DiscSector sector{};
    check(disc_read_sector(&disc, 0, &sector), "raw mode 2 sector");
    check(sector.mode == 2 && sector.data_offset == 24, "mode 2 data offset");
    check(sector.raw[24] == 24, "mode 2 user data follows the header");
    check(sector.submode == 0x64 && sector.data_length == 2324, "form 2 submode");
    check(!disc_read_sector(&disc, 1, &sector), "sector past the track is rejected");

    raw[15] = 1;
    check(disc_read_sector(&disc, 0, &sector), "raw mode 1 sector");
    check(sector.mode == 1 && sector.data_offset == 16, "mode 1 data offset");

    u8 iso[DISC_USER_DATA_SIZE];
    for (u32 i = 0; i < DISC_USER_DATA_SIZE; i++) {
        iso[i] = (u8)(0xA0 + (i & 0x0F));
    }
    Disc iso_disc{};
    iso_disc.present = true;
    iso_disc.file_count = 1;
    iso_disc.files[0].map.data = iso;
    iso_disc.files[0].map.size = DISC_USER_DATA_SIZE;
    iso_disc.files[0].sector_size = DISC_USER_DATA_SIZE;
    iso_disc.track_count = 1;
    iso_disc.tracks[0].number = 1;
    iso_disc.tracks[0].mode = DiscTrackMode::Mode2;
    iso_disc.tracks[0].end_lba = 1;
    iso_disc.lead_out_lba = 1;

    check(disc_read_sector(&iso_disc, 0, &sector), "iso sector");
    check(sector.raw[0] == 0x00 && sector.raw[1] == 0xFF && sector.raw[11] == 0x00, "iso sync");
    check(sector.raw[12] == 0x00 && sector.raw[13] == 0x02 && sector.raw[14] == 0x00 &&
              sector.raw[15] == 2,
          "iso header from lba 0");
    check(sector.data_offset == 24 && sector.raw[24] == iso[0], "iso user data");
}

static void test_disc_position_region() {
    Arena* arena = arena_create(1 << 20);
    u32 const sector_count = 80;
    u8* data = push_array(arena, u8, sector_count * DISC_SECTOR_SIZE);

    Disc disc{};
    disc.present = true;
    disc.file_count = 1;
    disc.files[0].map.data = data;
    disc.files[0].map.size = sector_count * DISC_SECTOR_SIZE;
    disc.files[0].sector_size = DISC_SECTOR_SIZE;
    disc.track_count = 3;

    disc.tracks[0].number = 1;
    disc.tracks[0].mode = DiscTrackMode::Mode2;
    disc.tracks[0].index0_lba = 0;
    disc.tracks[0].start_lba = 0;
    disc.tracks[0].end_lba = 5;
    disc.tracks[0].file_offset = 0;

    disc.tracks[1].number = 2;
    disc.tracks[1].mode = DiscTrackMode::Audio;
    disc.tracks[1].index0_lba = 5;
    disc.tracks[1].start_lba = 5;
    disc.tracks[1].end_lba = 10;
    disc.tracks[1].file_offset = 5 * DISC_SECTOR_SIZE;

    disc.tracks[2].number = 3;
    disc.tracks[2].mode = DiscTrackMode::Audio;
    disc.tracks[2].index0_lba = 10;
    disc.tracks[2].start_lba = 10;
    disc.tracks[2].end_lba = 80;
    disc.tracks[2].file_offset = 10 * DISC_SECTOR_SIZE;
    disc.lead_out_lba = 80;

    DiscPosition position{};
    check(disc_position(&disc, 3, &position), "position in track 1");
    check(position.track == 0x01 && position.index == 0x01, "track and index");
    check(position.relative.minute == 0x00 && position.relative.second == 0x00 &&
              position.relative.frame == 0x03,
          "relative msf");
    check(position.absolute.minute == 0x00 && position.absolute.second == 0x02 &&
              position.absolute.frame == 0x03,
          "absolute msf");

    check(disc_position(&disc, 10, &position), "position in track 3");
    check(position.track == 0x03 && position.relative.frame == 0x00, "audio track position");
    check(position.absolute.second == 0x02 && position.absolute.frame == 0x10,
          "audio absolute msf");
    check(!disc_position(&disc, 80, &position), "position past the lead-out is rejected");

    // Sector 4 holds the license line at user-data offset 20h.
    u8* license = data + 4 * DISC_SECTOR_SIZE;
    license[15] = 2;
    mem_copy(license + 24 + 0x20, "Sony Computer Entertainment Amer  ica ", 32);
    check(disc_detect_region(&disc, DiscRegion::Europe) == DiscRegion::America, "american region");
    mem_copy(license + 24 + 0x20, "Sony Computer Entertainment Euro pe   ", 32);
    check(disc_detect_region(&disc, DiscRegion::America) == DiscRegion::Europe, "european region");
    mem_copy(license + 24 + 0x20, "Sony Computer Entertainment Inc.\n", 32);
    check(disc_detect_region(&disc, DiscRegion::America) == DiscRegion::Japan, "japanese region");
    mem_set(license + 24 + 0x20, 0, 32);
    check(disc_detect_region(&disc, DiscRegion::Europe) == DiscRegion::Europe,
          "missing license falls back");

    arena_destroy(arena);
}

static void test_cdrom_registers() {
    Arena* arena = arena_create(64 << 20);
    Disc disc{};
    disc.present = true;
    MachineConfig config{};
    config.disc = &disc;
    Machine* machine = machine_create(arena, config);

    bus_write8(&machine->bus, 0x1F801800, 1);
    check((bus_read8(&machine->bus, 0x1F801800) & 3) == 1, "cdrom bank switch");
    bus_write8(&machine->bus, 0x1F801800, 0);
    check((bus_read8(&machine->bus, 0x1F801800) & 3) == 0, "cdrom bank 0");

    u32 word = bus_read32(&machine->bus, 0x1F801800);
    u8 byte = (u8)word;
    check(byte == (u8)(word >> 8) && byte == (u8)(word >> 16) && byte == (u8)(word >> 24),
          "cdrom hsts word replication");

    check((bus_read8(&machine->bus, 0x1F801800) & 0x08) != 0, "parameter empty initially");
    check((bus_read8(&machine->bus, 0x1F801800) & 0x10) != 0, "parameter ready initially");
    bus_write8(&machine->bus, 0x1F801802, 0x12);
    check((bus_read8(&machine->bus, 0x1F801800) & 0x08) == 0, "parameter not empty after a write");

    bus_write8(&machine->bus, 0x1F801800, 1);
    bus_write8(&machine->bus, 0x1F801803, 0x40);
    bus_write8(&machine->bus, 0x1F801800, 0);
    check((bus_read8(&machine->bus, 0x1F801800) & 0x08) != 0, "clrprm empties the fifo");

    bus_write8(&machine->bus, 0x1F801800, 1);
    bus_write8(&machine->bus, 0x1F801802, 0x00);
    check((bus_read8(&machine->bus, 0x1F801803) & 0xE0) == 0xE0, "hintmsk reserved bits");
    check((bus_read8(&machine->bus, 0x1F801803) & 0x07) == 0, "hintmsk value");
    bus_write8(&machine->bus, 0x1F801800, 3);
    check((bus_read8(&machine->bus, 0x1F801803) & 0xE0) == 0xE0, "hintsts reserved bits");

    bus_write8(&machine->bus, 0x1F801800, 1);
    bus_write8(&machine->bus, 0x1F801802, 0x1F);
    bus_write8(&machine->bus, 0x1F801803, 0x80);
    check((bus_read8(&machine->bus, 0x1F801800) & 3) == 0, "chprst resets the bank");
    bus_write8(&machine->bus, 0x1F801800, 1);
    check((bus_read8(&machine->bus, 0x1F801803) & 0x1F) == 0, "chprst clears hintmsk");

    arena_destroy(arena);
}

static void test_cdrom_inert() {
    Arena* arena = arena_create(64 << 20);
    Machine* machine = machine_create(arena, MachineConfig{});

    check(bus_read8(&machine->bus, 0x1F801800) == 0, "no image reads zero");
    bus_write8(&machine->bus, 0x1F801800, 3);
    check(bus_read8(&machine->bus, 0x1F801800) == 0, "no image ignores writes");

    arena_destroy(arena);
}

static void cdrom_promote(Machine* machine);

static void test_cdrom_causes() {
    Arena* arena = arena_create(64 << 20);
    Disc disc{};
    disc.present = true;
    MachineConfig config{};
    config.disc = &disc;
    Machine* machine = machine_create(arena, config);
    u32 const irq2 = 1u << INTERRUPTS_IRQ_CDROM;

    bus_write8(&machine->bus, 0x1F801800, 1);
    bus_write8(&machine->bus, 0x1F801802, 0x1F);
    bus_write8(&machine->bus, 0x1F801800, 0);

    bus_write8(&machine->bus, 0x1F801801, CDROM_CMD_INIT);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "init acknowledges first");
    check(machine->cdrom.pending_count == 1, "completion waits in the queue");
    check((bus_read16(&machine->bus, 0x1F801070) & irq2) != 0, "irq2 raised by the acknowledge");

    bus_write8(&machine->bus, 0x1F801800, 0);
    u8 ack_status = (u8)bus_read8(&machine->bus, 0x1F801801);
    check(ack_status == machine->cdrom.stat, "acknowledge returns the status byte");

    bus_write8(&machine->bus, 0x1F801800, 1);
    bus_write8(&machine->bus, 0x1F801803, 0x07);
    cdrom_promote(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_COMPLETE, "completion is promoted");
    machine_step(machine);
    check((bus_read16(&machine->bus, 0x1F801070) & irq2) != 0,
          "irq2 stays asserted for the completion");

    bus_write8(&machine->bus, 0x1F801803, 0x07);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_NONE, "all causes cleared");
    check((bus_read16(&machine->bus, 0x1F801070) & irq2) == 0, "irq2 released");

    bus_write8(&machine->bus, 0x1F801802, 0x00);
    bus_write8(&machine->bus, 0x1F801800, 0);
    bus_write8(&machine->bus, 0x1F801801, CDROM_CMD_NOP);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "masked cause is visible");
    check((bus_read16(&machine->bus, 0x1F801070) & irq2) == 0,
          "masked cause does not raise irq2");

    bus_write8(&machine->bus, 0x1F801801, CDROM_CMD_NOP);
    machine_step(machine);
    check(machine->cdrom.busy, "command waits while a cause is visible");
    bus_write8(&machine->bus, 0x1F801800, 1);
    bus_write8(&machine->bus, 0x1F801803, 0x07);
    machine_step(machine);
    check(!machine->cdrom.busy && machine->cdrom.cause == CDROM_CAUSE_ACK,
          "held command runs after the clear");

    arena_destroy(arena);
}

static void cdrom_send_command(Machine* machine, u8 command) {
    bus_write8(&machine->bus, 0x1F801800, 0);
    bus_write8(&machine->bus, 0x1F801801, command);
}

static void cdrom_send_param(Machine* machine, u8 value) {
    bus_write8(&machine->bus, 0x1F801800, 0);
    bus_write8(&machine->bus, 0x1F801802, value);
}

static void cdrom_clear_cause(Machine* machine) {
    bus_write8(&machine->bus, 0x1F801800, 1);
    bus_write8(&machine->bus, 0x1F801803, 0x07);
    bus_write8(&machine->bus, 0x1F801800, 0);
}

static u8 cdrom_result(Machine* machine) { return (u8)bus_read8(&machine->bus, 0x1F801801); }

// The HC05 needs a main-loop pass before the queued response becomes visible.
static void cdrom_promote(Machine* machine) {
    cdrom_step(&machine->cdrom, CDROM_PROMOTE_CYCLES);
}

static void test_cdrom_commands() {
    Arena* arena = arena_create(64 << 20);
    Disc disc{};
    disc.present = true;
    MachineConfig config{};
    config.disc = &disc;
    Machine* machine = machine_create(arena, config);

    cdrom_send_command(machine, CDROM_CMD_NOP);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "nop acknowledges");
    check(cdrom_result(machine) == machine->cdrom.stat, "nop returns the status");
    cdrom_clear_cause(machine);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_NONE, "nop cause cleared");

    cdrom_send_command(machine, CDROM_CMD_GETPARAM);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "getparam acknowledges");
    u8 param[5];
    for (u32 i = 0; i < 5; i++) {
        param[i] = cdrom_result(machine);
    }
    check(param[0] == machine->cdrom.stat && param[1] == machine->cdrom.mode, "getparam status and mode");
    check(param[2] == 0 && param[3] == 0 && param[4] == 0, "getparam filter and null byte");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_param(machine, 0x20);
    cdrom_send_command(machine, CDROM_CMD_TEST);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "test 20h acknowledges");
    check(cdrom_result(machine) == 0x95 && cdrom_result(machine) == 0x07 &&
              cdrom_result(machine) == 0x24 && cdrom_result(machine) == 0xC1,
          "test 20h version");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_param(machine, 0x21);
    cdrom_send_command(machine, CDROM_CMD_TEST);
    machine_step(machine);
    u8 switches = cdrom_result(machine);
    check((switches & 0x02) == 0 && (switches & 0x01) != 0, "test 21h stopped switches");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_param(machine, 0x22);
    cdrom_send_command(machine, CDROM_CMD_TEST);
    machine_step(machine);
    char region[10] = {};
    for (u32 i = 0; i < 7; i++) {
        region[i] = (char)cdrom_result(machine);
    }
    check(memcmp(region, "for U/C", 7) == 0, "test 22h region string");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_param(machine, 0x30);
    cdrom_send_command(machine, CDROM_CMD_TEST);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ERROR, "unknown test subfunction errors");
    check(cdrom_result(machine) == (u8)(machine->cdrom.stat | CDROM_STAT_ERROR),
          "test error status");
    check(cdrom_result(machine) == 0x10, "test error byte");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_command(machine, 0x50);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ERROR, "unsupported command errors");
    check(cdrom_result(machine) == (u8)(machine->cdrom.stat | CDROM_STAT_ERROR),
          "command error status");
    check(cdrom_result(machine) == 0x40, "command error byte");

    arena_destroy(arena);
}

static void cdrom_send_setloc(Machine* machine, u8 minute, u8 second, u8 frame) {
    cdrom_send_param(machine, minute);
    cdrom_send_param(machine, second);
    cdrom_send_param(machine, frame);
    cdrom_send_command(machine, CDROM_CMD_SETLOC);
}

static void test_cdrom_seek_location() {
    Arena* arena = arena_create(64 << 20);
    u8* data = push_array(arena, u8, 200 * DISC_USER_DATA_SIZE);
    Disc disc{};
    disc.present = true;
    disc.file_count = 1;
    disc.files[0].map.data = data;
    disc.files[0].map.size = 200 * DISC_USER_DATA_SIZE;
    disc.files[0].sector_size = DISC_USER_DATA_SIZE;
    disc.track_count = 1;
    disc.tracks[0].number = 1;
    disc.tracks[0].mode = DiscTrackMode::Mode2;
    disc.tracks[0].end_lba = 200;
    disc.lead_out_lba = 200;

    MachineConfig config{};
    config.disc = &disc;
    Machine* machine = machine_create(arena, config);

    cdrom_send_setloc(machine, 0x00, 0x02, 0x16);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "setloc acknowledges");
    cdrom_clear_cause(machine);
    machine_step(machine);
    check(machine->cdrom.target_lba == 16, "setloc target");

    cdrom_send_command(machine, CDROM_CMD_SEEKL);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "seek acknowledges");
    check((machine->cdrom.stat & CDROM_STAT_SEEKING) != 0, "seeking status");
    cdrom_clear_cause(machine);
    cdrom_step(&machine->cdrom, CDROM_SEEK_CYCLES);
    cdrom_promote(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_COMPLETE, "seek completes");
    check((machine->cdrom.stat & CDROM_STAT_SEEKING) == 0, "seek bit cleared");
    check(machine->cdrom.position_lba == 16, "seek position");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_command(machine, CDROM_CMD_GETLOCL);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "getlocl acknowledges");
    u8 loc[8];
    for (u32 i = 0; i < 8; i++) {
        loc[i] = cdrom_result(machine);
    }
    check(loc[0] == 0x00 && loc[1] == 0x02 && loc[2] == 0x16 && loc[3] == 0x02,
          "getlocl header");
    check(loc[4] == 0 && loc[5] == 0 && loc[6] == 0 && loc[7] == 0, "getlocl subheader");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_command(machine, CDROM_CMD_GETLOCP);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "getlocp acknowledges");
    u8 position[8];
    for (u32 i = 0; i < 8; i++) {
        position[i] = cdrom_result(machine);
    }
    check(position[0] == 0x01 && position[1] == 0x01, "getlocp track and index");
    check(position[2] == 0x00 && position[3] == 0x00 && position[4] == 0x16,
          "getlocp relative msf");
    check(position[5] == 0x00 && position[6] == 0x02 && position[7] == 0x16,
          "getlocp absolute msf");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_setloc(machine, 0x00, 0x05, 0x00);
    machine_step(machine);
    cdrom_clear_cause(machine);
    machine_step(machine);
    cdrom_send_command(machine, CDROM_CMD_SEEKL);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ERROR, "seek past the lead-out errors");
    check((cdrom_result(machine) & CDROM_STAT_SEEK_ERROR) != 0, "seek error status");
    check(cdrom_result(machine) == 0x04, "seek error byte");
    cdrom_clear_cause(machine);
    machine_step(machine);

    machine->cdrom.disc.tracks[0].mode = DiscTrackMode::Audio;
    machine->cdrom.position_lba = 0;
    cdrom_send_command(machine, CDROM_CMD_GETLOCL);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ERROR, "getlocl without a data sector errors");
    check((cdrom_result(machine) & CDROM_STAT_ERROR) != 0, "getlocl error status");
    check(cdrom_result(machine) == 0x80, "getlocl error byte");

    arena_destroy(arena);
}

static void test_cdrom_toc() {
    Arena* arena = arena_create(64 << 20);
    u8* data = push_array(arena, u8, 200 * DISC_USER_DATA_SIZE);
    Disc disc{};
    disc.present = true;
    disc.file_count = 1;
    disc.files[0].map.data = data;
    disc.files[0].map.size = 200 * DISC_USER_DATA_SIZE;
    disc.files[0].sector_size = DISC_USER_DATA_SIZE;
    disc.track_count = 14;
    for (u32 i = 0; i < 14; i++) {
        disc.tracks[i].number = (u8)(i + 1);
        disc.tracks[i].mode = i == 0 ? DiscTrackMode::Mode2 : DiscTrackMode::Audio;
        disc.tracks[i].start_lba = i * 10;
        disc.tracks[i].index0_lba = i * 10;
        disc.tracks[i].end_lba = (i + 1) * 10;
        disc.tracks[i].file_offset = i * 10 * DISC_USER_DATA_SIZE;
    }
    disc.tracks[13].end_lba = 200;
    disc.lead_out_lba = 200;

    MachineConfig config{};
    config.disc = &disc;
    Machine* machine = machine_create(arena, config);

    cdrom_send_command(machine, CDROM_CMD_GETTN);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "gettn acknowledges");
    check(cdrom_result(machine) == machine->cdrom.stat, "gettn status");
    check(cdrom_result(machine) == 0x01, "gettn first track");
    check(cdrom_result(machine) == 0x14, "gettn last track");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_param(machine, 0x02);
    cdrom_send_command(machine, CDROM_CMD_GETTD);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "gettd acknowledges");
    check(cdrom_result(machine) == machine->cdrom.stat, "gettd status");
    check(cdrom_result(machine) == 0x00, "gettd track minute");
    check(cdrom_result(machine) == 0x02, "gettd track second");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_param(machine, 0x00);
    cdrom_send_command(machine, CDROM_CMD_GETTD);
    machine_step(machine);
    check(cdrom_result(machine) == machine->cdrom.stat, "gettd lead-out status");
    check(cdrom_result(machine) == 0x00, "gettd lead-out minute");
    check(cdrom_result(machine) == 0x04, "gettd lead-out second");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_param(machine, 0x0F);
    cdrom_send_command(machine, CDROM_CMD_GETTD);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ERROR, "missing track errors");
    check(cdrom_result(machine) == (u8)(machine->cdrom.stat | CDROM_STAT_ERROR),
          "missing track status");
    check(cdrom_result(machine) == 0x10, "missing track error byte");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_param(machine, 0x1A);
    cdrom_send_command(machine, CDROM_CMD_GETTD);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ERROR, "non-bcd track errors");

    arena_destroy(arena);
}

static void test_cdrom_drive_state() {
    Arena* arena = arena_create(64 << 20);
    Disc disc{};
    disc.present = true;
    MachineConfig config{};
    config.disc = &disc;
    Machine* machine = machine_create(arena, config);

    cdrom_send_command(machine, CDROM_CMD_INIT);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "init acknowledges");
    cdrom_clear_cause(machine);
    cdrom_promote(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_COMPLETE, "init completes");
    cdrom_clear_cause(machine);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_NONE, "init cause cleared");
    check(machine->cdrom.mode == 0x20, "init selects whole-sector mode");
    check((machine->cdrom.stat & CDROM_STAT_MOTOR) != 0, "init starts the motor");

    cdrom_send_command(machine, CDROM_CMD_GETPARAM);
    machine_step(machine);
    check(cdrom_result(machine) == machine->cdrom.stat, "getparam status after init");
    check(cdrom_result(machine) == 0x20, "getparam mode after init");
    cdrom_result(machine);
    cdrom_result(machine);
    cdrom_result(machine);
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_param(machine, 0x80);
    cdrom_send_command(machine, CDROM_CMD_SETMODE);
    machine_step(machine);
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_param(machine, 0x01);
    cdrom_send_param(machine, 0x02);
    cdrom_send_command(machine, CDROM_CMD_SETFILTER);
    machine_step(machine);
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_command(machine, CDROM_CMD_GETPARAM);
    machine_step(machine);
    check(cdrom_result(machine) == machine->cdrom.stat, "getparam status after setmode");
    check(cdrom_result(machine) == 0x80, "setmode round trip");
    check(cdrom_result(machine) == 0x00, "getparam null byte");
    check(cdrom_result(machine) == 0x01 && cdrom_result(machine) == 0x02,
          "setfilter round trip");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_command(machine, CDROM_CMD_STOP);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "stop acknowledges");
    cdrom_clear_cause(machine);
    cdrom_promote(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_COMPLETE, "stop completes");
    check((machine->cdrom.stat & CDROM_STAT_MOTOR) == 0, "stop clears the motor");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_command(machine, CDROM_CMD_PAUSE);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "pause acknowledges");
    cdrom_clear_cause(machine);
    cdrom_promote(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_COMPLETE, "pause completes");
    check((machine->cdrom.stat & CDROM_STAT_MOTOR) != 0, "pause keeps the motor");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_command(machine, CDROM_CMD_MUTE);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "mute acknowledges");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_command(machine, CDROM_CMD_DEMUTE);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "demute acknowledges");
    cdrom_clear_cause(machine);
    machine_step(machine);

    cdrom_send_command(machine, CDROM_CMD_RESET);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "reset acknowledges");

    arena_destroy(arena);
}

static void test_cdrom_getid() {
    Arena* arena = arena_create(64 << 20);
    Disc disc{};
    disc.present = true;
    disc.region = DiscRegion::America;
    MachineConfig config{};
    config.disc = &disc;
    Machine* machine = machine_create(arena, config);

    cdrom_send_command(machine, CDROM_CMD_GETID);
    machine_step(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_ACK, "getid acknowledges");
    check(cdrom_result(machine) == machine->cdrom.stat, "getid ack status");
    cdrom_clear_cause(machine);
    cdrom_promote(machine);
    check(machine->cdrom.cause == CDROM_CAUSE_COMPLETE, "getid completes");

    u8 id[8];
    for (u32 i = 0; i < 8; i++) {
        id[i] = cdrom_result(machine);
    }
    check(id[0] == 0x02 && id[1] == 0x00 && id[2] == 0x20 && id[3] == 0x00,
          "getid response header");
    check(memcmp(id + 4, "SCEA", 4) == 0, "getid american scex");
    cdrom_clear_cause(machine);
    machine_step(machine);

    machine->cdrom.disc.region = DiscRegion::Europe;
    cdrom_send_command(machine, CDROM_CMD_GETID);
    machine_step(machine);
    cdrom_clear_cause(machine);
    cdrom_promote(machine);
    for (u32 i = 0; i < 8; i++) {
        id[i] = cdrom_result(machine);
    }
    check(memcmp(id + 4, "SCEE", 4) == 0, "getid european scex");
    cdrom_clear_cause(machine);
    machine_step(machine);

    machine->cdrom.disc.region = DiscRegion::Japan;
    cdrom_send_command(machine, CDROM_CMD_GETID);
    machine_step(machine);
    cdrom_clear_cause(machine);
    cdrom_promote(machine);
    for (u32 i = 0; i < 8; i++) {
        id[i] = cdrom_result(machine);
    }
    check(memcmp(id + 4, "SCEI", 4) == 0, "getid japanese scex");

    arena_destroy(arena);
}

static void test_cdrom_read() {
    Arena* arena = arena_create(64 << 20);
    u8* data = push_array(arena, u8, 200 * DISC_USER_DATA_SIZE);
    Disc disc{};
    disc.present = true;
    disc.file_count = 1;
    disc.files[0].map.data = data;
    disc.files[0].map.size = 200 * DISC_USER_DATA_SIZE;
    disc.files[0].sector_size = DISC_USER_DATA_SIZE;
    disc.track_count = 1;
    disc.tracks[0].number = 1;
    disc.tracks[0].mode = DiscTrackMode::Mode2;
    disc.tracks[0].end_lba = 200;
    disc.lead_out_lba = 200;

    MachineConfig config{};
    config.disc = &disc;
    Machine* machine = machine_create(arena, config);
    Cdrom* cdrom = &machine->cdrom;

    cdrom_send_setloc(machine, 0x00, 0x02, 0x00);
    cdrom_step(cdrom, 0);
    check(cdrom->cause == CDROM_CAUSE_ACK, "setloc acknowledges before read");
    cdrom_clear_cause(machine);

    cdrom_send_command(machine, CDROM_CMD_READN);
    cdrom_step(cdrom, 0);
    check(cdrom->cause == CDROM_CAUSE_ACK, "read acknowledges");
    check((cdrom->stat & CDROM_STAT_SEEKING) != 0, "read starts with a seek");
    cdrom_clear_cause(machine);
    cdrom_step(cdrom, CDROM_SEEK_CYCLES);
    check(cdrom->reading, "read is active");
    check((cdrom->stat & CDROM_STAT_READING) != 0, "reading status bit");

    cdrom_step(cdrom, CDROM_SECTOR_CYCLES - 1);
    check(cdrom->cause == CDROM_CAUSE_NONE, "no sector before the period");
    cdrom_step(cdrom, 1);
    check(cdrom->cause == CDROM_CAUSE_DATA, "data ready at the sector period");
    check(cdrom->last_data_lba == 0 && cdrom->position_lba == 1, "first sector position");
    check(cdrom->data_len == DISC_USER_DATA_SIZE && cdrom->data_pending, "sector staged");

    cdrom_step(cdrom, CDROM_SECTOR_CYCLES);
    check(cdrom->cause == CDROM_CAUSE_DATA, "the pending data cause stays visible");
    check(cdrom->position_lba == 2, "the skipped sector advances the position");
    cdrom_step(cdrom, CDROM_SECTOR_CYCLES);
    check(cdrom->position_lba == 3, "a second skipped sector advances the position again");
    cdrom_clear_cause(machine);
    cdrom_step(cdrom, CDROM_SECTOR_CYCLES);
    check(cdrom->cause == CDROM_CAUSE_DATA, "the next sector is delivered");
    check(cdrom->last_data_lba == 3, "newest sector delivered");
    cdrom_clear_cause(machine);

    cdrom_send_command(machine, CDROM_CMD_PAUSE);
    cdrom_step(cdrom, 0);
    check(cdrom->cause == CDROM_CAUSE_ACK, "pause acknowledges");
    cdrom_clear_cause(machine);
    cdrom_promote(machine);
    check(cdrom->cause == CDROM_CAUSE_COMPLETE, "pause completes");
    cdrom_clear_cause(machine);
    check(!cdrom->reading && (cdrom->stat & CDROM_STAT_READING) == 0, "pause stops reading");

    cdrom_send_param(machine, 0x80);
    cdrom_send_command(machine, CDROM_CMD_SETMODE);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);

    cdrom_send_command(machine, CDROM_CMD_READN);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);
    cdrom_step(cdrom, CDROM_SEEK_CYCLES);
    cdrom_step(cdrom, CDROM_SECTOR_CYCLES / 2 - 1);
    check(cdrom->cause == CDROM_CAUSE_NONE, "double speed waits half a period");
    cdrom_step(cdrom, 1);
    check(cdrom->cause == CDROM_CAUSE_DATA, "double speed delivers at half a period");
    cdrom_clear_cause(machine);

    cdrom_send_command(machine, CDROM_CMD_PAUSE);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);
    cdrom_promote(machine);
    cdrom_clear_cause(machine);

    cdrom_send_param(machine, 0x00);
    cdrom_send_command(machine, CDROM_CMD_SETMODE);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);

    cdrom_send_setloc(machine, 0x00, 0x04, 0x49); // LBA 199
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);
    cdrom_send_command(machine, CDROM_CMD_READN);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);
    cdrom_step(cdrom, CDROM_SEEK_CYCLES);
    cdrom_step(cdrom, CDROM_SECTOR_CYCLES);
    check(cdrom->cause == CDROM_CAUSE_DATA && cdrom->last_data_lba == 199,
          "last sector before the lead-out");
    cdrom_clear_cause(machine);
    cdrom_step(cdrom, CDROM_SECTOR_CYCLES);
    check(cdrom->cause == CDROM_CAUSE_END, "end cause at the lead-out");
    check(!cdrom->reading, "reading stops at the lead-out");

    arena_destroy(arena);
}

static void test_cdrom_data_window() {
    Arena* arena = arena_create(64 << 20);
    Disc disc{};
    disc.present = true;
    MachineConfig config{};
    config.disc = &disc;
    Machine* machine = machine_create(arena, config);
    Cdrom* cdrom = &machine->cdrom;

    for (u32 i = 0; i < DISC_USER_DATA_SIZE; i++) {
        cdrom->data[i] = (u8)i;
    }
    cdrom->data_len = DISC_USER_DATA_SIZE;
    cdrom->data_pending = true;
    cdrom->data_pos = 0;
    cdrom->data_request = false;

    bus_write8(&machine->bus, 0x1F801800, 0);
    bus_write8(&machine->bus, 0x1F801803, 0x80); // BFRD
    check((bus_read8(&machine->bus, 0x1F801800) & 0x40) != 0, "drqsts after bfrd");
    for (u32 i = 0; i < DISC_USER_DATA_SIZE; i++) {
        check((u8)bus_read8(&machine->bus, 0x1F801802) == (u8)i, "data byte order");
    }
    check((bus_read8(&machine->bus, 0x1F801800) & 0x40) == 0, "drqsts clears at the end");
    check((u8)bus_read8(&machine->bus, 0x1F801802) == cdrom->data[DISC_USER_DATA_SIZE - 8],
          "2048 mode pad byte");

    for (u32 i = 0; i < DISC_DATA_WINDOW_SIZE; i++) {
        cdrom->data[i] = (u8)(i * 3u);
    }
    cdrom->data_len = DISC_DATA_WINDOW_SIZE;
    cdrom->data_pending = true;
    cdrom->data_pos = 0;
    cdrom->data_request = false;

    bus_write8(&machine->bus, 0x1F801803, 0x80);
    check((bus_read8(&machine->bus, 0x1F801800) & 0x40) != 0, "drqsts for the whole sector");
    u32 word = bus_read32(&machine->bus, 0x1F801802);
    check((u8)word == cdrom->data[0] && (u8)(word >> 8) == cdrom->data[1] &&
              (u8)(word >> 16) == cdrom->data[2] && (u8)(word >> 24) == cdrom->data[3],
          "word read returns four successive bytes");
    check((u8)bus_read8(&machine->bus, 0x1F801802) == cdrom->data[4],
          "word read advanced the cursor by four");
    for (u32 i = 5; i < DISC_DATA_WINDOW_SIZE; i++) {
        bus_read8(&machine->bus, 0x1F801802);
    }
    check((bus_read8(&machine->bus, 0x1F801800) & 0x40) == 0,
          "drqsts clears at the end of the whole sector");
    check((u8)bus_read8(&machine->bus, 0x1F801802) == cdrom->data[DISC_DATA_WINDOW_SIZE - 4],
          "2340 mode pad byte");

    arena_destroy(arena);
}

static void test_cdrom_xa_filter() {
    Arena* arena = arena_create(64 << 20);
    u32 const sector_count = 8;
    u8* data = push_array(arena, u8, sector_count * DISC_SECTOR_SIZE);
    for (u32 i = 0; i < sector_count; i++) {
        u8* sector = data + i * DISC_SECTOR_SIZE;
        sector[15] = 2;
    }
    data[1 * DISC_SECTOR_SIZE + 16] = 0; // file 0
    data[1 * DISC_SECTOR_SIZE + 17] = 0; // channel 0
    data[1 * DISC_SECTOR_SIZE + 18] = 0x64; // audio + real-time
    data[2 * DISC_SECTOR_SIZE + 16] = 1;    // file 1
    data[2 * DISC_SECTOR_SIZE + 17] = 2;    // channel 2
    data[2 * DISC_SECTOR_SIZE + 18] = 0x64;

    Disc disc{};
    disc.present = true;
    disc.file_count = 1;
    disc.files[0].map.data = data;
    disc.files[0].map.size = sector_count * DISC_SECTOR_SIZE;
    disc.files[0].sector_size = DISC_SECTOR_SIZE;
    disc.track_count = 1;
    disc.tracks[0].number = 1;
    disc.tracks[0].mode = DiscTrackMode::Mode2;
    disc.tracks[0].end_lba = sector_count;
    disc.lead_out_lba = sector_count;

    MachineConfig config{};
    config.disc = &disc;
    Machine* machine = machine_create(arena, config);
    Cdrom* cdrom = &machine->cdrom;

    // XA mode consumes real-time audio sectors without a host cause.
    cdrom_send_param(machine, 0x40);
    cdrom_send_command(machine, CDROM_CMD_SETMODE);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);
    cdrom_send_setloc(machine, 0x00, 0x02, 0x00);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);
    cdrom_send_command(machine, CDROM_CMD_READN);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);
    cdrom_step(cdrom, CDROM_SEEK_CYCLES);

    cdrom_step(cdrom, CDROM_SECTOR_CYCLES);
    check(cdrom->cause == CDROM_CAUSE_DATA && cdrom->last_data_lba == 0, "data sector arrives");
    cdrom_clear_cause(machine);
    cdrom_step(cdrom, CDROM_SECTOR_CYCLES);
    check(cdrom->cause == CDROM_CAUSE_NONE && cdrom->position_lba == 2,
          "real-time XA sector is consumed");
    cdrom_step(cdrom, CDROM_SECTOR_CYCLES);
    check(cdrom->cause == CDROM_CAUSE_NONE && cdrom->position_lba == 3,
          "second real-time XA sector is consumed");
    cdrom_step(cdrom, CDROM_SECTOR_CYCLES);
    check(cdrom->cause == CDROM_CAUSE_DATA && cdrom->last_data_lba == 3,
          "data after XA sectors arrives");
    cdrom_clear_cause(machine);

    // Filtering drops non-matching real-time sectors and keeps data.
    cdrom_send_command(machine, CDROM_CMD_PAUSE);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);
    cdrom_promote(machine);
    cdrom_clear_cause(machine);
    cdrom_send_param(machine, 0x08);
    cdrom_send_command(machine, CDROM_CMD_SETMODE);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);
    cdrom_send_param(machine, 0x01);
    cdrom_send_param(machine, 0x02);
    cdrom_send_command(machine, CDROM_CMD_SETFILTER);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);
    cdrom_send_setloc(machine, 0x00, 0x02, 0x00);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);
    cdrom_send_command(machine, CDROM_CMD_READN);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);
    cdrom_step(cdrom, CDROM_SEEK_CYCLES);

    cdrom_step(cdrom, CDROM_SECTOR_CYCLES);
    check(cdrom->cause == CDROM_CAUSE_DATA && cdrom->last_data_lba == 0, "filter data sector");
    cdrom_clear_cause(machine);
    cdrom_step(cdrom, CDROM_SECTOR_CYCLES);
    check(cdrom->cause == CDROM_CAUSE_NONE, "filter mismatch is dropped");
    cdrom_step(cdrom, CDROM_SECTOR_CYCLES);
    check(cdrom->cause == CDROM_CAUSE_DATA && cdrom->last_data_lba == 2,
          "filter match is delivered");
    cdrom_clear_cause(machine);

    // Without XA mode or filtering, real-time sectors reach the host.
    cdrom_send_command(machine, CDROM_CMD_PAUSE);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);
    cdrom_promote(machine);
    cdrom_clear_cause(machine);
    cdrom_send_param(machine, 0x00);
    cdrom_send_command(machine, CDROM_CMD_SETMODE);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);
    cdrom_send_setloc(machine, 0x00, 0x02, 0x00);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);
    cdrom_send_command(machine, CDROM_CMD_READN);
    cdrom_step(cdrom, 0);
    cdrom_clear_cause(machine);
    cdrom_step(cdrom, CDROM_SEEK_CYCLES);

    cdrom_step(cdrom, CDROM_SECTOR_CYCLES);
    check(cdrom->cause == CDROM_CAUSE_DATA && cdrom->last_data_lba == 0, "plain data sector");
    cdrom_clear_cause(machine);
    cdrom_step(cdrom, CDROM_SECTOR_CYCLES);
    check(cdrom->cause == CDROM_CAUSE_DATA && cdrom->last_data_lba == 1,
          "real-time sector reaches the host without XA or filtering");

    arena_destroy(arena);
}

static void test_cdrom_dma() {
    Arena* arena = arena_create(64 << 20);
    Disc disc{};
    disc.present = true;
    MachineConfig config{};
    config.disc = &disc;
    Machine* machine = machine_create(arena, config);
    Cdrom* cdrom = &machine->cdrom;

    for (u32 i = 0; i < DISC_USER_DATA_SIZE; i++) {
        cdrom->data[i] = (u8)(i ^ 0x5Au);
    }
    cdrom->data_len = DISC_USER_DATA_SIZE;
    cdrom->data_pending = true;
    cdrom->data_pos = 0;
    cdrom->data_request = false;

    bus_write8(&machine->bus, 0x1F801800, 0);
    bus_write8(&machine->bus, 0x1F801803, 0x80); // BFRD

    bus_write32(&machine->bus, 0x1F8010F0, DMA_DPCR_RESET | 0x00008000u);
    bus_write32(&machine->bus, 0x1F8010F4, 0x00880000u);
    bus_write32(&machine->bus, 0x1F8010B0, 0x00100000u); // D3_MADR
    bus_write32(&machine->bus, 0x1F8010B4, 512u);        // D3_BCR, manual words
    bus_write32(&machine->bus, 0x1F8010B8, 0x11000000u); // start, device to RAM

    dma_run_pending(machine);
    for (u32 i = 0; i < DISC_USER_DATA_SIZE; i++) {
        check(machine->bus.ram[0x100000 + i] == (u8)(i ^ 0x5Au), "cdrom dma byte order");
    }
    check((machine->dma.channel[DMA_CHANNEL_CDROM].chcr & DMA_CHCR_START) == 0,
          "cdrom dma clears start");
    check(machine->dma.channel[DMA_CHANNEL_CDROM].madr == 0x00100800u, "cdrom dma advances madr");
    check((machine->dma.interrupt & (1u << (24 + DMA_CHANNEL_CDROM))) != 0,
          "cdrom dma raises the channel flag");
    check(!cdrom->data_request, "cdrom dma drains the window");

    // Starting with no prepared data completes and releases the channel.
    bus_write32(&machine->bus, 0x1F8010B0, 0x00101000u);
    bus_write32(&machine->bus, 0x1F8010B4, 4u);
    bus_write32(&machine->bus, 0x1F8010B8, 0x11000000u);
    dma_run_pending(machine);
    check((machine->dma.channel[DMA_CHANNEL_CDROM].chcr & DMA_CHCR_START) == 0,
          "empty cdrom dma releases the channel");
    check(machine->dma.cdrom_underflow_reported, "empty cdrom dma reports a diagnostic");

    arena_destroy(arena);
}

static void test_file_map() {
    // Map a small temporary file read-only and release it.
    char const* path = "psx2_file_map_test.tmp";
    u8 const content[5] = {1, 2, 3, 4, 5};
    std::FILE* file = std::fopen(path, "wb");
    check(file != nullptr, "file_map temp create");
    check(std::fwrite(content, 1, sizeof(content), file) == sizeof(content), "file_map temp write");
    std::fclose(file);

    FileMap map{};
    check(file_map(str_from_cstr(path), &map), "file_map maps");
    check(map.size == sizeof(content), "file_map size");
    check(std::memcmp(map.data, content, sizeof(content)) == 0, "file_map contents");
    file_unmap(&map);
    check(map.data == nullptr && map.size == 0, "file_unmap clears");
    check(std::remove(path) == 0, "file_map temp remove");
    check(!file_map("psx2_missing_file.tmp", &map), "file_map rejects missing");
}

static void test_sio0_registers() {
    Arena* arena = arena_create(64 << 20);
    Machine* machine = machine_create(arena, MachineConfig{});

    bus_write16(&machine->bus, 0x1F801048, 0x000D);
    check(bus_read16(&machine->bus, 0x1F801048) == 0x000D, "sio0 mode round trip");

    bus_write16(&machine->bus, 0x1F80104A, 0x1003);
    check(bus_read16(&machine->bus, 0x1F80104A) == 0x1003, "sio0 ctrl round trip");

    bus_write16(&machine->bus, 0x1F80104E, 0x0088);
    check(bus_read16(&machine->bus, 0x1F80104E) == 0x0088, "sio0 baud round trip");

    // A byte store to DR is one data byte and starts a transfer.
    bus_write8(&machine->bus, 0x1F801040, 0x42);
    check(machine->sio0.transfer_active, "sio0 byte starts a transfer");
    check(machine->sio0.pending_byte == 0x42, "sio0 byte reaches the engine");
    check((bus_read16(&machine->bus, 0x1F801044) & SIO0_STAT_TX_READY) != 0,
          "sio0 reports tx ready");

    // CTRL.6 restores the power-on register values and aborts the transfer.
    bus_write16(&machine->bus, 0x1F80104A, 0x0040);
    check(bus_read16(&machine->bus, 0x1F801048) == 0, "sio0 mode reset");
    check(bus_read16(&machine->bus, 0x1F80104A) == 0, "sio0 ctrl reset");
    check(bus_read16(&machine->bus, 0x1F80104E) == 0, "sio0 baud reset");
    check(!machine->sio0.transfer_active, "sio0 reset aborts the transfer");

    arena_destroy(arena);
}

static void test_memory_card_format() {
    Arena* arena = arena_create(1 << 20);
    u8* data = push_array(arena, u8, MEMORY_CARD_SIZE);
    memory_card_format(data);

    check(data[0] == 'M' && data[1] == 'C', "card header");
    check(data[MEMORY_CARD_SECTOR_SIZE - 1] == 0x0E, "empty card checksum");
    check(data[MEMORY_CARD_SECTOR_SIZE - 1] == memory_card_frame_checksum(data),
          "header checksum");

    for (u32 i = 1; i < 16; i++) {
        u8* frame = data + (iz)i * MEMORY_CARD_SECTOR_SIZE;
        check(frame[0] == 0xA0, "free directory state");
        check(frame[MEMORY_CARD_SECTOR_SIZE - 1] == memory_card_frame_checksum(frame),
              "directory checksum");
    }
    for (u32 i = 16; i < 36; i++) {
        u8* frame = data + (iz)i * MEMORY_CARD_SECTOR_SIZE;
        check(frame[0] == 0xFF && frame[3] == 0xFF, "empty broken-sector entry");
        check(frame[MEMORY_CARD_SECTOR_SIZE - 1] == memory_card_frame_checksum(frame),
              "broken-sector checksum");
    }

    arena_destroy(arena);
}

static void card_write_packet(MemoryCard* card, u16 address, u8 const* data, u8 checksum) {
    memory_card_receive(card, MEMORY_CARD_ADDRESS);
    memory_card_receive(card, 'W');
    memory_card_receive(card, 0x00);
    memory_card_receive(card, 0x00);
    memory_card_receive(card, (u8)(address >> 8));
    memory_card_receive(card, (u8)address);
    for (u32 i = 0; i < MEMORY_CARD_SECTOR_SIZE; i++) {
        memory_card_receive(card, data[i]);
    }
    memory_card_receive(card, checksum);
}

static void card_read_packet(MemoryCard* card, u16 address, u8* out) {
    memory_card_receive(card, MEMORY_CARD_ADDRESS);
    memory_card_receive(card, 'R');
    memory_card_receive(card, 0x00);
    memory_card_receive(card, 0x00);
    memory_card_receive(card, (u8)(address >> 8));
    memory_card_receive(card, (u8)address);
    // Acknowledge 1, acknowledge 2, confirmed address MSB/LSB.
    memory_card_receive(card, 0x00);
    memory_card_receive(card, 0x00);
    memory_card_receive(card, 0x00);
    memory_card_receive(card, 0x00);
    for (u32 i = 0; i < MEMORY_CARD_SECTOR_SIZE; i++) {
        out[i] = card->tx;
        memory_card_receive(card, 0x00);
    }
    check(card->tx == card->checksum, "read checksum");
    memory_card_receive(card, 0x00);
    check(card->tx == 0x47, "read end byte");
    memory_card_receive(card, 0x00);
    check(!card->ack, "read ends without ack");
}

static void test_memory_card_protocol() {
    Arena* arena = arena_create(1 << 20);
    MemoryCard card{};
    card.data = push_array(arena, u8, MEMORY_CARD_SIZE);
    card.flag = 0x08;
    memory_card_format(card.data);
    memory_card_reset_protocol(&card);

    // Address selection reports the flag and requests the command byte.
    check(memory_card_receive(&card, MEMORY_CARD_ADDRESS), "card address");
    check(card.tx == 0x08, "flag before write");
    check(card.ack, "card acks the address");

    // Get ID.
    memory_card_receive(&card, 'S');
    u8 const id_replies[8] = {0x5A, 0x5D, 0x5C, 0x5D, 0x04, 0x00, 0x00, 0x80};
    for (u32 i = 0; i < 8; i++) {
        check(card.tx == id_replies[i], "id reply");
        memory_card_receive(&card, 0x00);
    }
    check(!card.ack, "id ends without ack");

    // Write sector 1 and verify the image changed.
    u8 sector[MEMORY_CARD_SECTOR_SIZE];
    for (u32 i = 0; i < MEMORY_CARD_SECTOR_SIZE; i++) {
        sector[i] = (u8)i;
    }
    u16 const address = 1;
    u8 checksum = (u8)(address >> 8) ^ (u8)address;
    for (u32 i = 0; i < MEMORY_CARD_SECTOR_SIZE; i++) {
        checksum ^= sector[i];
    }

    memory_card_reset_protocol(&card);
    card_write_packet(&card, address, sector, checksum);
    check(card.tx == 0x5C, "write acknowledge 1");
    memory_card_receive(&card, 0x00);
    check(card.tx == 0x5D, "write acknowledge 2");
    memory_card_receive(&card, 0x00);
    check(card.tx == 0x47, "write good end byte");
    memory_card_receive(&card, 0x00);
    check(!card.ack, "write ends without ack");
    check(std::memcmp(card.data + (iz)address * MEMORY_CARD_SECTOR_SIZE, sector,
                      MEMORY_CARD_SECTOR_SIZE) == 0,
          "write stored the sector");
    check(card.flag == 0x00, "flag clears after a write");

    // Read it back.
    u8 readback[MEMORY_CARD_SECTOR_SIZE] = {};
    memory_card_reset_protocol(&card);
    card_read_packet(&card, address, readback);
    check(std::memcmp(readback, sector, MEMORY_CARD_SECTOR_SIZE) == 0,
          "read returned the written sector");

    // A bad checksum leaves the sector unchanged.
    u8 before[MEMORY_CARD_SECTOR_SIZE];
    mem_copy(before, card.data + (iz)address * MEMORY_CARD_SECTOR_SIZE, MEMORY_CARD_SECTOR_SIZE);
    u8 bad_sector[MEMORY_CARD_SECTOR_SIZE];
    mem_copy(bad_sector, sector, MEMORY_CARD_SECTOR_SIZE);
    bad_sector[0] ^= 0xFF;

    memory_card_reset_protocol(&card);
    card_write_packet(&card, address, bad_sector, checksum);
    memory_card_receive(&card, 0x00);
    memory_card_receive(&card, 0x00);
    check(card.tx == 0x4E, "bad checksum end byte");
    check(std::memcmp(card.data + (iz)address * MEMORY_CARD_SECTOR_SIZE, before,
                      MEMORY_CARD_SECTOR_SIZE) == 0,
          "bad checksum leaves the sector unchanged");

    // An out-of-range sector reports FFFFh and aborts.
    memory_card_reset_protocol(&card);
    memory_card_receive(&card, MEMORY_CARD_ADDRESS);
    memory_card_receive(&card, 'R');
    memory_card_receive(&card, 0x00);
    memory_card_receive(&card, 0x00);
    memory_card_receive(&card, 0x04);
    memory_card_receive(&card, 0x00);
    check(card.tx == 0x5C, "invalid sector acknowledge 1");
    memory_card_receive(&card, 0x00);
    check(card.tx == 0x5D, "invalid sector acknowledge 2");
    memory_card_receive(&card, 0x00);
    check(card.tx == 0xFF, "invalid confirmed address MSB");
    memory_card_receive(&card, 0x00);
    check(card.tx == 0xFF, "invalid confirmed address LSB");
    memory_card_receive(&card, 0x00);
    check(!card.ack, "invalid sector aborts");

    // A packet reset clears protocol state but keeps the card image.
    memory_card_reset_protocol(&card);
    check(std::memcmp(card.data + (iz)address * MEMORY_CARD_SECTOR_SIZE, sector,
                      MEMORY_CARD_SECTOR_SIZE) == 0,
          "protocol reset preserves the card image");

    arena_destroy(arena);
}

int main() {
    test_str();
    test_arena();
    test_bus_cycles();
    test_cpu_cycles();
    test_machine_cycles();
    test_muldiv_cycles();
    test_gte_cycles();
    test_load_completes_on_interrupt();
    test_disc_msf();
    test_disc_cue();
    test_disc_sector();
    test_disc_position_region();
    test_cdrom_registers();
    test_cdrom_causes();
    test_cdrom_inert();
    test_cdrom_commands();
    test_cdrom_seek_location();
    test_cdrom_toc();
    test_cdrom_drive_state();
    test_cdrom_getid();
    test_cdrom_read();
    test_cdrom_data_window();
    test_cdrom_xa_filter();
    test_cdrom_dma();
    test_file_map();
    test_sio0_registers();
    test_memory_card_format();
    test_memory_card_protocol();
    std::println("psx2_base: ok");
    return 0;
}
