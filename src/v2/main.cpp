#include "base.h"
#include "machine.h"
#include "str_format.h"
#include "tty.h"

#include <cstdio>
#include <print>
#include <string_view>

static Str prompt_bios_path(char* buffer, iz capacity) {
    std::print("BIOS path: ");
    std::fflush(stdout);
    if (!std::fgets(buffer, (int)capacity, stdin)) {
        return {};
    }
    return str_trim(str_from_cstr(buffer));
}

int main(int argc, char** argv) {
    char const* bios_arg = nullptr;

    for (int i = 1; i < argc; i++) {
        std::string_view arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            std::println("Usage: {} [BIOS path]", argv[0]);
            return 0;
        } else if (arg.starts_with("--")) {
            std::println(stderr, "unknown option: {}", arg);
            return 1;
        } else if (!bios_arg) {
            bios_arg = argv[i];
        } else {
            std::println(stderr, "unexpected argument: {}", arg);
            return 1;
        }
    }

    char bios_buffer[1024] = {};
    Str bios_path =
        bios_arg ? str_from_cstr(bios_arg) : prompt_bios_path(bios_buffer, (iz)sizeof(bios_buffer));
    if (!bios_path.len) {
        std::println(stderr, "no BIOS path provided");
        return 1;
    }

    Arena* persistent = arena_create(64 << 20);
    Arena* scratch = arena_create(4 << 20);

    Str bios_data;
    if (!file_read(persistent, bios_path, &bios_data)) {
        std::println(stderr, "could not read BIOS: {}", bios_path);
        return 1;
    }
    if (bios_data.len != (iz)BUS_BIOS_SIZE) {
        std::println(stderr, "invalid BIOS size: expected {}, got {}", (iz)BUS_BIOS_SIZE,
                     bios_data.len);
        return 1;
    }

    Machine* machine = machine_create(persistent, scratch, bios_data.data, bios_data.len);
    Tty tty{};

    std::println("loaded BIOS: {}", bios_path);

    for (;;) {
        machine_step(machine);
        tty_poll_bios(&tty, &machine->cpu);

        if (tty.len > 0) {
            for (iz i = 0; i < tty.len; i++) {
                std::fputc(tty.data[i], stdout);
            }
            std::fflush(stdout);
            tty.len = 0;
        }
    }
}
