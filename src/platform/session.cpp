#include "session.h"

#include "debug_server.h"
#include "gpu.h"
#include "machine.h"
#include "sideload.h"
#include "tty.h"

#include <cstdio>
#include <print>

static void flush_tty(Tty* tty) {
    if (tty->len == 0) {
        return;
    }
    for (iz i = 0; i < tty->len; i++) {
        std::fputc(tty->data[i], stdout);
    }
    std::fflush(stdout);
    tty->len = 0;
}

struct SideloadState {
    Str exe_data;
    bool pending = false;
};

enum class SideloadStep {
    Continue,
    Failed,
};

// Loads the PS-EXE once the BIOS has booted far enough to provide a kernel.
bool session_apply_sideload(Machine* machine, Str exe_data, DebugServer* debug,
                            bool break_at_entry) {
    PsxExe exe{};
    if (!psx_exe_load(machine, exe_data, &exe)) {
        std::println(stderr, "invalid PS-EXE");
        return false;
    }
    bool pal = (machine->gpu.status & (1u << 20)) != 0;
    std::println("sideloaded EXE at entry {:08x} (video {})", exe.entry, pal ? "PAL" : "NTSC");
    std::fflush(stdout);
    if (debug && break_at_entry) {
        debug_server_arm_entry(debug, exe.entry);
    }
    return true;
}

// Advances the boot-to-sideload handoff by the cycles the last run consumed.
// The BIOS boot lands on the shared sideload hook, where the PS-EXE replaces
// the shell.
static SideloadStep sideload_step(Machine* machine, SideloadState* sideload, u64 cycles,
                                  u64* boot_budget, DebugServer* debug, bool break_at_entry) {
    if (!sideload->pending) {
        return SideloadStep::Continue;
    }
    if (sideload_at_hook(machine->cpu.pc)) {
        sideload->pending = false;
        return session_apply_sideload(machine, sideload->exe_data, debug, break_at_entry)
                   ? SideloadStep::Continue
                   : SideloadStep::Failed;
    }
    if (*boot_budget <= cycles) {
        *boot_budget = 0;
        std::println(stderr, "BIOS did not reach the sideload hook");
        return SideloadStep::Failed;
    }
    *boot_budget -= cycles;
    return SideloadStep::Continue;
}

// The scheduled run stops before an observation PC. After the poller has seen
// it, acknowledge it so the next run executes that instruction without
// resetting the device cursors.
static void ack_watch(Machine* machine, SideloadState const* sideload) {
    if (!machine_watch_contains(machine, machine->cpu.pc)) {
        return;
    }
    bool at_hook = sideload_at_hook(machine->cpu.pc);
    if (at_hook && sideload->pending) {
        return;
    }
    machine_ack_watch(machine);
}

// One-shot dump of the pixel writer tags and VRAM for the requested field.
struct TagDump {
    Str path;
    u32 field = 0;
    bool done = false;
};

static void maybe_dump_tags(Machine* machine, TagDump* dump) {
    if (dump->path.len == 0 || dump->done || !machine->gpu.tag_ready) {
        return;
    }
    dump->done = true;

    Arena* scratch = arena_create(8 << 20);
    DEFER({ arena_destroy(scratch); });
    Str tags_path = str_concat(scratch, dump->path, str_from_cstr(".tags"));
    Str vram_path = str_concat(scratch, dump->path, str_from_cstr(".vram"));
    char* tags_c = str_to_cstr(scratch, tags_path);
    char* vram_c = str_to_cstr(scratch, vram_path);

    bool ok = true;
    if (FILE* f = std::fopen(tags_c, "wb")) {
        std::fwrite(machine->gpu.tag_snapshot, sizeof(u16), GPU_VRAM_PIXELS, f);
        std::fclose(f);
    } else {
        ok = false;
    }
    if (FILE* f = std::fopen(vram_c, "wb")) {
        std::fwrite(machine->gpu.vram, sizeof(u16), GPU_VRAM_PIXELS, f);
        std::fclose(f);
    } else {
        ok = false;
    }

    GpuDisplayArea area = gpu_display_area(&machine->gpu);
    std::println("trace: field {} tags {} vram {} display {},{} {}x{}", machine->gpu.field_index,
                 ok ? "written" : "failed", ok ? "written" : "failed", area.x, area.y, area.width,
                 area.height);
    std::fflush(stdout);
}

SessionResult session_run(SessionConfig const& config) {
    CHECK(config.machine);
    Machine* machine = config.machine;
    DebugServer* debug = config.debug;
    HostFrontend const& host = config.host;

    Tty tty{};
    SideloadState sideload{config.exe_data, config.sideload_pending};
    u64 boot_budget = SIDELOAD_BOOT_BUDGET;
    TagDump dump{config.tag_dump_path, config.tag_dump_field, false};
    u64 fields = 0;

    for (;;) {
        if (host.should_continue && !host.should_continue(host.ctx)) {
            break;
        }
        if (machine->spu_clock == SpuClock::Host && host.audio_wanted) {
            u32 wanted = host.audio_wanted(host.ctx);
            if (wanted > 0) {
                machine_audio_sync(machine, wanted);
            }
        }

        u64 frame_start = host.now_ns ? host.now_ns(host.ctx) : 0;

        // A listener with nothing attached costs one non-blocking poll per
        // field. It must never wait: the accept timeout is what turned a
        // leftover halt into 50 ms per field. The precise path and the
        // per-instruction hooks only engage while a client is attached, so
        // `--debug-json` can stay open for a whole session without changing
        // emulation speed.
        if (debug && !debug_server_has_client(debug)) {
            debug_server_poll_idle(debug);
        }

        for (;;) {
            if (host.should_continue && !host.should_continue(host.ctx)) {
                return {true, fields};
            }
            bool attached = debug != nullptr && debug_server_has_client(debug);
            bool use_precise = config.precise || attached;
            if (debug && use_precise && !debug_server_should_step(debug)) {
                continue;
            }
            u64 cycles = use_precise ? machine_step(machine)
                                     : machine_run(machine, 4'000'000, host.stop_on_frame);
            if (debug && attached) {
                debug_server_after_step(debug);
            }
            tty_poll_bios(&tty, &machine->cpu);
            if (host.flush_chunks) {
                flush_tty(&tty);
            }
            if (sideload_step(machine, &sideload, cycles, &boot_budget, debug,
                              config.break_at_entry) == SideloadStep::Failed) {
                return {false, fields};
            }
            if (!use_precise) {
                ack_watch(machine, &sideload);
            }
            if (machine->gpu.frame_ready) {
                break;
            }
        }

        machine->gpu.frame_ready = false;
        fields++;
        flush_tty(&tty);
        maybe_dump_tags(machine, &dump);
        if (host.after_field) {
            host.after_field(host.ctx);
        }
        if (host.pace && host.now_ns) {
            host.pace(host.ctx, frame_start + gpu_field_duration_ns(&machine->gpu));
        }
    }
    return {true, fields};
}
