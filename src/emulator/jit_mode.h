#pragma once

#include "base.h"

// Host-code generation policy. `Auto` enables the JIT when the build and host
// support it; `On` requests it explicitly and reports when it is unavailable.
enum class JitMode : u8 {
    Off,
    On,
    Auto,
};
