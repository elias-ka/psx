#include <fmt/base.h>
#include <spdlog/common.h>
#include <spdlog/spdlog.h>

#include "core/bios.hpp"
#include "core/mips/interpreter.hpp"
#include "core/system.hpp"

int main(int argc, char* argv[]) {
    if (argc != 2) {
        fmt::println("Usage: {} <BIOS PATH>", argv[0]);
        return 1;
    }

    const auto bios = Core::BIOS::FromFile(argv[1]);
    if (!bios) {
        fmt::println("Could not load BIOS");
        return 1;
    }

    spdlog::set_level(spdlog::level::debug);

    Core::System system{*bios};
    Core::MIPS::Interpreter& interpreter = system.GetInterpreter();

    for (int i = 0; i < 1000000000; ++i) {
        interpreter.Step();
    }
}
