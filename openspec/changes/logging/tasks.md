# Tasks

## 1. Dependency

- [x] 1.1 Add spdlog v1.17.0 to `externals/CMakeLists.txt` through CPM with tests, examples, and install off, and `SPDLOG_NO_EXCEPTIONS` on; link it into `psx_core` and verify a clean configure fetches it and the full preset build succeeds.
- [x] 1.2 Verify the dependency stays headless: configure `out/build/headless` with `-DPSX_BUILD_SDL=OFF` and confirm `psx_cli`, `psx_test`, and `psx_test_cpu` build and link against spdlog without SDL.

## 2. Logging layer

- [x] 2.1 Add `src/core/log.h` with the `Level` enum, the `Channel` enum (core, cpu, bus, dma, gpu, spu, cdrom, disc, mdec, gte, sio0, sio1, pad, card, timers, interrupts, machine, jit, host, shell, count), `SourceLoc`, `init`, `shutdown`, `set_level`, `add_file_sink`, the `write` template, and the `LOG_*` macros; verify no spdlog header appears in it and that a translation unit including only `log.h` compiles.
- [x] 2.2 Implement `src/core/log.cpp`: keep one spdlog logger per channel in an array indexed by `Channel`, share the console sink across them, and forward records with the logger's own level filtering. Verify `LOG_INFO(Channel::Gpu, ...)` prints `[info][gpu] <file>:<line>: message` and a `LOG_DEBUG` at info level prints nothing.
- [x] 2.3 Add `src/core/log_file_sink.h/.cpp` with `LogFileSink final : spdlog::sinks::base_sink<std::mutex>` opening its path in append mode, formatting through the sink's formatter, flushing each record, and enforcing a `max_bytes` cap (0 = unlimited) by truncating and continuing. Verify a record reaches the file with level and source location, that an unwritable path is reported without stopping the process, and that a capped sink never keeps more than the cap plus one record.
- [x] 2.4 Add unit coverage in `psx_test`: level filtering (including `Off`), per-channel override (one channel raised, one silenced), source file and line present, file sink output, the unlimited and capped file sink modes (cap truncates and keeps the newest records), and a bad path reported. Verify `ctest --test-dir out/build/x64-windows -R psx_base` passes.
- [x] 2.5 Verify thread safety: write from two threads in a test and confirm every line holds exactly one complete record; verify the full suite still passes.

## 3. Frontend wiring

- [x] 3.1 Initialise logging in `src/cli/main.cpp` at `Level::Info` before the workload starts, and shut it down before returning; verify `psx_cli --help` and a short headless run still work and a `LOG_INFO` appears on stdout.
- [x] 3.2 Initialise logging in `src/app/main.cpp` and add a `psx.log` file sink beside the executable; verify a launched game writes the log next to the binary and the window still starts.
- [x] 3.3 Document the logging entry point and the `LOG_*` macros in `docs/logging.md`, including level filtering and sink setup; verify the documented snippet compiles against the real header.
- [x] 3.4 Convert the app-layer diagnostics to `LOG_*` on the `Shell` and `Host` channels: the frontend's SDL and audio errors, the audio-stats summary, the emulation summary, and the CLI's missing-BIOS error; leave the interactive BIOS prompt as plain output. Verify the app starts, logs to `psx.log`, and `psx_cli --help` still works.

## 4. Integration checks

- [x] 4.1 Build all preset targets and run `ctest --test-dir out/build/x64-windows -R psx --output-on-failure`; verify 18/18 still pass with logging linked into every target.
- [x] 4.2 Run `openspec validate "logging" --strict` and confirm the change is valid.

## Workflow follow-up

- Commit the dependency, the logging layer, and the frontend wiring as separate small commits.
- Archive the change once the user has reviewed it.
