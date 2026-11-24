// SPU audio harness. Boots the BIOS, sideloads a PS-EXE, and captures the
// frames the SPU delivers instead of sending them to an audio device, so the
// tests need no host audio hardware and stay deterministic.

#include "base.h"
#include "machine.h"
#include "spu.h"
#include "str_format.h"
#include "test_harness.h"
#include "tty.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <print>
#include <string_view>

namespace {

constexpr iz CAPTURE_SECONDS = 20;
constexpr iz CAPTURE_FRAMES = 44100 * CAPTURE_SECONDS;
constexpr iz CAPTURE_SAMPLES = CAPTURE_FRAMES * 2;

// A capture must be audible but must not be a wall of full-scale samples.
constexpr f64 MIN_RMS = 100.0;
constexpr f64 MAX_CLIPPED_RATIO = 0.01;

struct Capture {
    s16* samples;
    iz len; // interleaved left/right sample count
    iz capacity;
    bool overflow;
};

void capture_push(void* ctx, s16 const* frames, u32 frame_count) {
    Capture* capture = (Capture*)ctx;
    iz count = (iz)frame_count * 2;
    if (capture->len + count > capture->capacity) {
        capture->overflow = true;
        count = capture->capacity - capture->len;
        if (count < 0) {
            count = 0;
        }
    }
    mem_copy(capture->samples + capture->len, frames, count * (iz)sizeof(s16));
    capture->len += count;
}

struct AudioStats {
    iz frames;
    f64 rms;
    s32 peak;
    iz clipped;
};AudioStats capture_stats(Capture const* capture) {
    AudioStats stats{};
    stats.frames = capture->len / 2;
    s64 sum = 0;
    for (iz i = 0; i < capture->len; i++) {
        s32 sample = capture->samples[i];
        sum += (s64)sample * (s64)sample;
        s32 magnitude = sample < 0 ? -sample : sample;
        if (magnitude > stats.peak) {
            stats.peak = magnitude;
        }
        if (magnitude >= 32767) {
            stats.clipped++;
        }
    }
    stats.rms = capture->len > 0 ? std::sqrt((f64)sum / (f64)capture->len) : 0.0;
    return stats;
}

// Checks the alternating hard-panned output of spu/stereo: the first quarter of
// a four-second capture is left-panned and the third quarter is right-panned.
bool capture_is_alternating_stereo(Capture const* capture) {
    iz frames = capture->len / 2;
    iz quarter = frames / 4;
    if (quarter <= 0) {
        return false;
    }
    f64 left[2] = {};
    f64 right[2] = {};
    for (iz q = 0; q < 2; q++) {
        iz begin = (q == 0 ? 0 : 2) * quarter;
        for (iz i = begin; i < begin + quarter; i++) {
            s32 l = capture->samples[i * 2];
            s32 r = capture->samples[i * 2 + 1];
            left[q] += (f64)(l < 0 ? -l : l);
            right[q] += (f64)(r < 0 ? -r : r);
        }
    }
    return left[0] > right[0] * 2.0 && right[1] > left[1] * 2.0;
}

struct AudioTest {
    Str name;
    Str exe_path;
    u32 frames;
    u32 check; // 0 = none, 1 = alternating hard-panned stereo
};

constexpr iz MANIFEST_ENTRIES = 32;

struct AudioManifest {
    AudioTest entries[MANIFEST_ENTRIES];
    iz count;
};

bool audio_manifest_load(AudioManifest* manifest, Str data) {
    manifest->count = 0;
    Str rest = data;
    while (rest.len > 0) {
        Cut line = str_cut(rest, '\n');
        rest = line.tail;
        Str text = str_trim(line.head);
        if (text.len == 0 || text.data[0] == '#') {
            continue;
        }
        Cut first = str_cut(text, '|');
        Cut second = first.ok ? str_cut(first.tail, '|') : Cut{};
        if (!first.ok || !second.ok || manifest->count >= MANIFEST_ENTRIES) {
            return false;
        }
        AudioTest entry{};
        entry.name = str_trim(first.head);
        entry.exe_path = str_trim(second.head);
        Cut third = str_cut(second.tail, '|');
        Str frames_text = third.ok ? third.head : second.tail;
        entry.frames = (u32)std::strtoul((char const*)str_trim(frames_text).data, nullptr, 10);
        if (third.ok) {
            Str check = str_trim(third.tail);
            if (check == "stereo") {
                entry.check = 1;
            } else if (check.len != 0) {
                return false;
            }
        }
        if (!entry.name.len || !entry.exe_path.len || entry.frames == 0) {
            return false;
        }
        manifest->entries[manifest->count++] = entry;
    }
    return true;
}

void write_u32_le(std::FILE* file, u32 value) {
    u8 bytes[4] = {(u8)(value & 0xFFu), (u8)((value >> 8) & 0xFFu), (u8)((value >> 16) & 0xFFu),
                   (u8)((value >> 24) & 0xFFu)};
    std::fwrite(bytes, 1, sizeof(bytes), file);
}

void write_u16_le(std::FILE* file, u16 value) {
    u8 bytes[2] = {(u8)(value & 0xFFu), (u8)((value >> 8) & 0xFFu)};
    std::fwrite(bytes, 1, sizeof(bytes), file);
}

// 44.1 kHz signed 16-bit stereo, so a dump can be compared or listened to.
bool dump_wav(Arena* arena, Str dir, Str name, Capture const* capture) {
    Scratch scratch = scratch_begin(arena);
    char* path = (char*)arena_push(scratch.arena, dir.len + name.len + 8, 1);
    iz len = 0;
    mem_copy(path + len, dir.data, dir.len);
    len += dir.len;
    path[len++] = '/';
    mem_copy(path + len, name.data, name.len);
    len += name.len;
    mem_copy(path + len, ".wav", 4);
    len += 4;
    path[len] = '\0';

    std::FILE* file = std::fopen(path, "wb");
    if (!file) {
        scratch_end(scratch);
        return false;
    }
    u32 data_bytes = (u32)(capture->len * (iz)sizeof(s16));
    std::fwrite("RIFF", 1, 4, file);
    write_u32_le(file, 36u + data_bytes);
    std::fwrite("WAVE", 1, 4, file);
    std::fwrite("fmt ", 1, 4, file);
    write_u32_le(file, 16);
    write_u16_le(file, 1); // PCM
    write_u16_le(file, 2); // channels
    write_u32_le(file, 44100);
    write_u32_le(file, 44100u * 4u);
    write_u16_le(file, 4);
    write_u16_le(file, 16);
    std::fwrite("data", 1, 4, file);
    write_u32_le(file, data_bytes);
    if (capture->len > 0) {
        std::fwrite(capture->samples, sizeof(s16), (uz)capture->len, file);
    }
    std::fclose(file);
    scratch_end(scratch);
    return true;
}

void usage(char const* program) {    std::println("Usage: {} --bios <path> [--manifest <path>] [--budget <cycles>] "
                 "[--dump-wav <dir>] [test...]",
                 program);
    std::println("  --bios PATH       BIOS image used to boot the test PS-EXEs");
    std::println("  --manifest PATH   audio manifest (default roms/tests/spu_audio_tests.txt)");
    std::println("  --budget N        emulated-cycle budget per test (default {})",
                 HARNESS_DEFAULT_BUDGET);
    std::println("  --dump-wav DIR    write each capture as a 44.1 kHz stereo WAV");
    std::println("  --host-clock      drive the SPU from a synthetic 44.1 kHz consumer");
}

struct Options {
    char const* bios = nullptr;
    char const* manifest = "roms/tests/spu_audio_tests.txt";
    char const* dump_dir = nullptr;
    u32 budget = HARNESS_DEFAULT_BUDGET;
    bool host_clock = false;
    Str test_names[32];
    iz test_count = 0;
};

// Wall-clock cost of a run, split so the boot cost does not hide the
// emulation rate of the captured audio.
struct TestTiming {
    f64 emulated_seconds;
    f64 boot_seconds;
    f64 capture_seconds;
};

using Clock = u64;

f64 seconds_since(Clock start) {
    return (f64)(os_time_ns() - start) / 1'000'000'000.0;
}

bool run_test(TestHarness* harness, Capture* capture, AudioTest const* entry, Str manifest_base,
              char const* dump_dir, TestTiming* timing, bool host_clock) {
    Machine* machine = harness->machine;

    std::print("[{}] ", entry->name);

    Str exe_path = str_join(harness->arena, manifest_base, entry->exe_path);
    if (!file_exists(exe_path)) {
        std::println("MISSING exe: {}",
                     std::string_view((char const*)exe_path.data, (size_t)exe_path.len));
        return false;
    }

    capture->len = 0;
    capture->overflow = false;
    tty_reset(&harness->tty);
    machine_reset(machine);
    machine_set_spu_clock(machine, SpuClock::Cycle);

    Clock boot_start = os_time_ns();
    if (!harness_boot_bios(harness)) {
        std::println("FAIL (BIOS did not reach hook)");
        return false;
    }

    Str exe_data;
    if (!file_read(harness->arena, exe_path, &exe_data)) {
        std::println("FAIL (could not read EXE)");
        return false;
    }
    PsxExe exe;
    if (!psx_exe_load(machine, exe_data, &exe)) {
        std::println("FAIL (invalid PS-EXE)");
        return false;
    }

    // The BIOS boot already produces frames; start the capture at the handoff
    // so only the sideloaded program's audio is measured.
    capture->len = 0;
    timing->boot_seconds = seconds_since(boot_start);

    // Capture a fixed amount of audio instead of waiting for a TTY marker:
    // these demos loop forever and report nothing through the BIOS console.
    if (host_clock) {
        machine_set_spu_clock(machine, SpuClock::Host);
    }

    Clock capture_start = os_time_ns();
    iz target = (iz)entry->frames * 2;
    u64 start = machine->cpu.cycles_total;
    u32 delivered = 0;
    while (machine->cpu.cycles_total - start < harness->cycle_budget) {
        u64 remaining = harness->cycle_budget - (machine->cpu.cycles_total - start);
        machine_run(machine, remaining < 4096 ? remaining : 4096, false);
        if (host_clock) {
            // The synthetic device consumes one frame per 768 emulated cycles,
            // so production follows time rather than the field cadence.
            u32 consumed = (u32)((machine->cpu.cycles_total - start) / SPU_SAMPLE_CYCLES);
            if (consumed > delivered) {
                machine_audio_sync(machine, consumed - delivered);
                delivered = consumed;
            }
        }
        if (capture->len >= target) {
            break;
        }
        if (machine_watch_contains(machine, machine->cpu.pc)) {
            machine_ack_watch(machine);
        }
    }
    spu_flush(&machine->spu);
    timing->capture_seconds = seconds_since(capture_start);
    timing->emulated_seconds = (f64)entry->frames / 44100.0;

    AudioStats stats = capture_stats(capture);
    bool ok = true;
    if (stats.frames < (iz)entry->frames) {
        std::println("FAIL (captured {} of {} frames)", stats.frames, (iz)entry->frames);
        ok = false;
    } else if (stats.rms < MIN_RMS) {
        std::println("FAIL (silent capture, rms {:.1f})", stats.rms);
        ok = false;
    } else if ((f64)stats.clipped > (f64)capture->len * MAX_CLIPPED_RATIO) {
        std::println("FAIL ({} clipped samples of {})", stats.clipped, capture->len);
        ok = false;
    }
    if (ok && entry->check == 1 && !capture_is_alternating_stereo(capture)) {
        std::println("FAIL (left/right panning does not alternate)");
        ok = false;
    }

    if (dump_dir) {
        if (!dump_wav(harness->arena, str_from_cstr(dump_dir), entry->name, capture)) {
            std::println("FAIL (could not write WAV)");
            ok = false;
        }
    }

    if (ok) {
        f64 rate = timing->capture_seconds > 0.0
                       ? timing->emulated_seconds / timing->capture_seconds
                       : 0.0;
        std::println("PASS (frames={} rms={:.1f} peak={} clipped={} emulated={:.3f}s "
                     "boot={:.2f}s capture={:.2f}s rate={:.2f}x clock={})",
                     stats.frames, stats.rms, stats.peak, stats.clipped,
                     timing->emulated_seconds, timing->boot_seconds, timing->capture_seconds, rate,
                     host_clock ? "host" : "cycle");
    }
    if (!ok && harness->tty.len > 0) {
        std::println(stderr, "  tty: {}",
                     std::string_view((char const*)harness->tty.data, (size_t)harness->tty.len));
    }
    return ok;
}

} // namespace

int main(int argc, char** argv) {
    Options options;

    for (int i = 1; i < argc; i++) {
        std::string_view arg = argv[i];
        if (arg == "--bios" && i + 1 < argc) {
            options.bios = argv[++i];
        } else if (arg == "--manifest" && i + 1 < argc) {
            options.manifest = argv[++i];
        } else if (arg == "--budget" && i + 1 < argc) {
            options.budget = (u32)std::strtoul(argv[++i], nullptr, 10);
        } else if (arg == "--dump-wav" && i + 1 < argc) {
            options.dump_dir = argv[++i];
        } else if (arg == "--host-clock") {
            options.host_clock = true;
        } else if (arg == "--help" || arg == "-h") {
            usage(argv[0]);
            return 0;
        } else if (arg.starts_with("--")) {
            std::println(stderr, "unknown option: {}", arg);
            return 1;
        } else if (options.test_count < (iz)countof(options.test_names)) {
            options.test_names[options.test_count++] = str_from_cstr(argv[i]);
        }
    }

    if (!options.bios) {
        std::println(stderr, "missing --bios");
        usage(argv[0]);
        return 1;
    }

    Arena* persistent = arena_create(64 << 20);

    Str bios_data;
    if (!file_read(persistent, str_from_cstr(options.bios), &bios_data)) {
        std::println(stderr, "could not read BIOS: {}", options.bios);
        return 1;
    }
    if (bios_data.len != (iz)BUS_BIOS_SIZE) {
        std::println(stderr, "invalid BIOS size: expected {}, got {}", (iz)BUS_BIOS_SIZE,
                     bios_data.len);
        return 1;
    }

    Capture capture{};
    capture.capacity = CAPTURE_SAMPLES;
    capture.samples = push_array(persistent, s16, capture.capacity);

    SpuAudioSink sink{};
    sink.push = capture_push;
    sink.ctx = &capture;

    MachineConfig config{};
    config.bios = bios_data.data;
    config.bios_len = bios_data.len;
    config.audio_sink = &sink;
    Machine* machine = machine_create(persistent, config);

    Str manifest_data;
    if (!file_read(persistent, str_from_cstr(options.manifest), &manifest_data)) {
        std::println(stderr, "could not read manifest: {}", options.manifest);
        return 1;
    }
    AudioManifest manifest{};
    if (!audio_manifest_load(&manifest, manifest_data)) {
        std::println(stderr, "invalid manifest: {}", options.manifest);
        return 1;
    }
    Str manifest_base = path_dir(str_from_cstr(options.manifest));

    TestHarness harness{};
    harness.arena = persistent;
    harness.machine = machine;
    harness.cycle_budget = options.budget;


    iz ran = 0;
    iz passed = 0;
    iz failed = 0;
    f64 emulated_total = 0.0;
    f64 capture_total = 0.0;

    for (iz i = 0; i < manifest.count; i++) {
        AudioTest* entry = &manifest.entries[i];
        bool selected = options.test_count == 0;
        for (iz j = 0; j < options.test_count; j++) {
            if (entry->name == options.test_names[j]) {
                selected = true;
                break;
            }
        }
        if (!selected) {
            continue;
        }
        ran++;
        TestTiming timing{};
        if (run_test(&harness, &capture, entry, manifest_base, options.dump_dir, &timing,
                     options.host_clock)) {
            passed++;
            emulated_total += timing.emulated_seconds;
            capture_total += timing.capture_seconds;
        } else {
            failed++;
        }
    }

    std::println("summary: {} ran, {} passed, {} failed", ran, passed, failed);
    if (capture_total > 0.0) {
        std::println("throughput: {:.3f} s emulated in {:.3f} s of capture, {:.2f}x real time",
                     emulated_total, capture_total, emulated_total / capture_total);
    }
    arena_destroy(persistent);
    return failed == 0 ? 0 : 1;
}
