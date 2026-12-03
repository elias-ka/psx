# Logging

Every target logs through `psx::log` from `src/core/log.h`. The header includes
no spdlog header; only `log.cpp` and `log_file_sink.*` see the library.

```cpp
#include "log.h"

psx::log::init(psx::log::Level::Info);
DEFER({ psx::log::shutdown(); });

LOG_INFO(Cdrom, "mounted disc: {}", path);
LOG_DEBUG(Gpu, "draw {}", tag);
```

The first macro argument is the bare channel enumerator; `LOG_GENERIC(level,
channel, ...)` expands it to `psx::log::Channel::<channel>`.

Each record carries the level, the channel, the source file, line, and function,
and the message:

```text
[cdrom] <info> launch.cpp:42 read_toc: mounted disc: roms/Spyro.cue
```

A record written from a lambda prints `lambda` in place of `operator ()`.

## Levels

`trace`, `debug`, `info`, `warning`, `error`, `critical`, and `off`, in that
order. `set_level` sets the default for every channel; `set_level(channel,
level)` overrides one:

```cpp
psx::log::set_level(psx::log::Level::Warning);
psx::log::set_level(psx::log::Channel::Cdrom, psx::log::Level::Trace); // dig into CD-ROM
psx::log::set_level(psx::log::Channel::Gpu, psx::log::Level::Off);     // silence the GPU
```

A record below the channel's level is dropped before its arguments are
formatted, so an `Off` channel costs one table lookup.

## Channels

`core`, `cpu`, `bus`, `dma`, `gpu`, `spu`, `cdrom`, `disc`, `mdec`, `gte`,
`sio0`, `sio1`, `pad`, `card`, `timers`, `interrupts`, `machine`, `jit`, `host`,
`shell`.

## Sinks

`init` installs a coloured console sink: levels up to warning go to stdout, the
rest to stderr, and colours disappear when the output is redirected.

`add_file_sink(path, max_bytes)` appends the same records, without colour, to a
file and flushes every record. `max_bytes` of 0 means unlimited; when a record
would take the file past the cap, the file is emptied and keeps the newest
records.

The windowed application installs `psx.log` beside the executable, capped at
1 MiB. The CLI logs to the console only.
