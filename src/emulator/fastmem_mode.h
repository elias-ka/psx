#pragma once

#include "base.h"

// Guest-window policy. `Auto` uses the window when the build and host support
// it; `On` requests it explicitly and reports when it is unavailable.
enum class FastmemMode : u8 {
    Off,
    On,
    Auto,
};
