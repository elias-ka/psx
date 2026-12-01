# Proposal

## Why

Diagnostics are `std::print`/`std::println` calls scattered across the emulator,
host, tests, and tools. There are no levels, no source locations, no way to send
the same message to a terminal and a file, and no way to silence a noisy area
without deleting the call. The windowed shell already showed why this hurts: to
get its output into a panel it had to redirect stdio and fight the console.

## What Changes

- Add spdlog through CPM as the logging library, built without exceptions.
- Add a small `log` namespace in `src/core` over spdlog: a `Level` enum
  (trace, debug, info, warning, error, critical, off), a `Channel` enum naming
  each subsystem (core, cpu, bus, dma, gpu, spu, cdrom, disc, mdec, gte, sio0,
  sio1, pad, card, timers, interrupts, machine, jit, host, shell), an
  `init`/`shutdown` pair, level control, a console sink with per-level colours,
  and a `LogFileSink` that writes the same records to a file without colours,
  with an optional size cap (zero means unlimited; at the cap the file is
  emptied and keeps the newest records).
- Every log record carries the source `__FILE__` and `__LINE__` of the call and
  the subsystem channel that produced it.
- Levels can be set globally or per channel, so a noisy subsystem is turned up
  without turning everything else up.
- Initialise logging in the two frontends: the windowed application adds a file
  sink beside the binary, the CLI stays console-only.
- **BREAKING (spec)**: `platform/build-config` currently forbids fetching any
  formatting or logging package; that requirement is replaced, because spdlog
  bundles its own `{fmt}` and is now a deliberate dependency.

Explicitly out of scope: converting the remaining `std::print` calls in the emulator, tests, and tools (the app layer uses the logger), guest TTY
output (BIOS/PS-EXE printf stays a separate stream), and any in-application log
panel.

## Capabilities

### New Capabilities

- `core/logging`: the `log` namespace, its levels, subsystem channels, source
  locations, console and file sinks, and the guarantee that logging works with
  exceptions and RTTI disabled.

### Modified Capabilities

- `platform/build-config`: spdlog replaces the "no formatting or logging
  package" rule.

## Impact

- `externals/CMakeLists.txt`: a pinned spdlog package with tests and examples
  off and exceptions disabled.
- `src/core/log.h`, `src/core/log.cpp`, `src/core/log_file_sink.h`,
  `src/core/log_file_sink.cpp`: the new logging layer; `psx_core` links spdlog.
- `src/app/main.cpp`, `src/cli/main.cpp`: initialise logging and install sinks.
- `src/CMakeLists.txt`: link spdlog into `psx_core` so every target inherits it.
- Existing `std::print` calls remain until a later change converts them.
