#include "base.h"
#include "launch.h"
#include "log.h"
#include "options.h"
#include "session.h"

#include <cstdio>
#include <print>

static Str prompt_bios_path(char* buffer, iz capacity) {
    std::print("BIOS path: ");
    std::fflush(stdout);
    if (!std::fgets(buffer, (int)capacity, stdin)) {
        return {};
    }
    return str_trim(str_from_cstr(buffer));
}

static bool null_should_continue(void*) { return true; }

int main(int argc, char** argv) {
    psx::log::init(psx::log::Level::Info);
    DEFER({ psx::log::shutdown(); });
    LOG_INFO(psx::log::Channel::Host, "psx_cli started");

    Options options;
    int parsed = options_parse(argc, argv, FrontendKind::Cli, &options);
    if (parsed > 0) {
        return 0;
    }
    if (parsed < 0) {
        return 1;
    }

    char bios_buffer[1024] = {};
    if (options.bios.len == 0 && options.exe.len == 0 && options.cd.len == 0) {
        options.bios = prompt_bios_path(bios_buffer, (iz)sizeof(bios_buffer));
        if (options.bios.len == 0) {
            LOG_ERROR(psx::log::Channel::Host, "no BIOS path provided");
            return 1;
        }
    }

    Launch launch{};
    if (!launch_prepare(options, LaunchHost{}, &launch)) {
        launch_finish(&launch);
        return 1;
    }
    DEFER({ launch_finish(&launch); });

    SessionConfig config{};
    config.machine = launch.machine;
    config.debug = launch.debug;
    config.exe_data = launch.exe_data;
    config.sideload_pending = launch.sideload_pending;
    config.precise = options.precise;
    config.break_at_entry = options.break_at_entry;
    config.tag_dump_path = options.tag_dump;
    config.tag_dump_field = options.trace_field;

    // The scheduled run stops at the BIOS TTY call sites, so the poller sees
    // every write without single-stepping the whole boot.
    config.host.should_continue = null_should_continue;
    config.host.flush_chunks = true;

    SessionResult result = session_run(config);
    return result.ok ? 0 : 1;
}
