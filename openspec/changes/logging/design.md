# Design

## Context

See `proposal.md - Why`. Constraints that shape the implementation:

- Every target compiles with exceptions and RTTI disabled, including `psx_core`.
- `psx_core` links and builds without SDL; a logging dependency must not drag
  SDL into the headless tests.
- `AGENTS.md` forbids inheritance and virtual dispatch in the core; spdlog's
  sink interface is an inheritance-based extension point.
- Dependencies come through CPM into `externals/`, built as `SYSTEM` and
  `EXCLUDE_FROM_ALL`.

## Goals / Non-Goals

**Goals:**

- One `log` namespace in `src/core` that every target uses.
- Levels, source locations, a coloured console sink, and a file sink.
- Works with the project's exception and RTTI settings.
- Safe to call from the emulation worker and the main thread.

**Non-Goals:**

- Converting existing `std::print` call sites in this change.
- Per-channel colour and per-channel sink routing; a channel has its own level
  only.
- Guest TTY output, which stays its own stream.
- An in-application log panel (a later change can add a sink for it).

## Decisions

### D1: spdlog v1.17.0 through CPM, tests and examples off

```cmake
CPMAddPackage(
  NAME spdlog
  GIT_REPOSITORY https://github.com/gabime/spdlog
  GIT_TAG v1.17.0
  OPTIONS
    "SPDLOG_BUILD_TESTS OFF"
    "SPDLOG_BUILD_EXAMPLE OFF"
    "SPDLOG_NO_EXCEPTIONS ON"
)
```

- `SPDLOG_NO_EXCEPTIONS` makes spdlog abort instead of throwing, matching the
  project-wide no-exceptions rule; `SPDLOG_BUILD_TESTS` and `_EXAMPLE` are off
  so the configure stays small.
- Bundled `{fmt}` is used rather than `SPDLOG_USE_STD_FORMAT`, because the
  project already mixes `std::format` and `std::print` and the bundled path is
  the one spdlog tests most.
- Alternatives: a home-grown logger (no inheritance, ~500 lines, but colour
  handling, thread safety, formatting, and file rotation are all things to
  reinvent); this change takes the library the user asked for.

### D2: The public header hides spdlog

`core/log.h` includes no spdlog header. It exposes:

```cpp
namespace log {
enum class Level : u8 { Trace, Debug, Info, Warning, Error, Critical, Off };
enum class Channel : u8 {
    Core, Cpu, Bus, Dma, Gpu, Spu, Cdrom, Disc, Mdec, Gte,
    Sio0, Sio1, Pad, Card, Timers, Interrupts, Machine, Jit, Host, Shell,
    Count,
};
struct SourceLoc { char const* file; u32 line; };

void init(Level level);              // console sink, flush on warning and above
void shutdown();
void set_level(Level level);         // default for every channel
void set_level(Channel channel, Level level); // one channel override
bool add_file_sink(Str path);        // LogFileSink, plain text

template <typename... Args>
void write(Channel channel, Level level, SourceLoc loc, spdlog::format_string_t<Args...> fmt,
           Args&&... args);

#define LOG_INFO(channel, ...) \
    ::log::write((channel), ::log::Level::Info, {__FILE__, __LINE__}, __VA_ARGS__)
// ... LOG_TRACE, LOG_DEBUG, LOG_WARNING, LOG_ERROR, LOG_CRITICAL
}
```

- Macros supply `__FILE__` and `__LINE__`, so a call site reads
  `LOG_INFO(log::Channel::Cdrom, "mounted disc: {}", path)`.
- The `Channel` array holds one spdlog logger per channel, indexed by the
  enum. Each logger is named after its channel, so the pattern renders the
  channel with `%n`, and each logger carries its channel's level, so `enabled`
  is one indexed pointer plus spdlog's own level test. A sink added later is
  pushed into every logger's sink list.
- The template converts our enums and `SourceLoc` into spdlog's level and
  source location, then forwards to that channel's logger. spdlog types stay in
  `log.cpp` and `log_file_sink.*`, which keeps compile times and the dependency
  surface small.
- Alternative considered: one level table plus a single logger with the channel
  formatted into the message; rejected because every record would pay for a
  second formatting pass and the logger would have to filter before spdlog does.

### D3: `LogFileSink` derives from `base_sink<std::mutex>` — a justified deviation

`core/log_file_sink.h` declares:

```cpp
class LogFileSink final : public spdlog::sinks::base_sink<std::mutex> {
public:
    // `max_bytes` 0 means unlimited. At the cap the file is truncated and
    // logging continues with the newest records.
    LogFileSink(std::string path, u64 max_bytes = 0);
    bool open();   // reports a path it cannot open; the sink stays inert
protected:
    void sink_it_(spdlog::details::log_msg const& msg) override;
    void flush_() override;
};
```

This is inheritance and virtual dispatch inside the core, which the house rules
normally forbid. It is justified because it is spdlog's only supported way to
add a sink, it is confined to one file with no other core code depending on the
class hierarchy, and the alternative (duplicating spdlog's sink base) would be
worse. `base_sink<std::mutex>` also gives the per-record locking the spec
requires.

The sink owns a `FILE*` opened in append mode, writes
`formatter->format(msg)` plus a newline, and flushes every record so a crash
still leaves the tail on disk. It keeps a running byte count so the cap costs
one comparison per record; when appending would exceed `max_bytes` it truncates
the file first (`freopen` in `"w"` mode, or `ftruncate` plus a seek), resets the
count, then writes. A single record longer than the cap is written whole into
the emptied file, so the cap is a soft bound of one record. It reports an
unopenable path from `open()` and stays inert instead of failing the process.

### D4: Colours come from spdlog's colour sinks

The console sink is `spdlog::sinks::stdout_color_sink_mt`, which detects a
terminal and emits ANSI colours per level, falling back to plain text when
redirected. No custom colour code, and the same output on Windows and Linux.

### D5: Initialisation lives in the frontends

- `log::init(Level::Info)` installs the console sink and sets the default
  logger.
- The windowed application additionally calls `log::add_file_sink("psx.log")`
  beside the binary, so a double-click launch leaves a log without any stdio
  redirection.
- The CLI and tests call `log::init` only; tests can pass `Level::Off` or add a
  memory sink through spdlog directly.

Before `init` the logger is spdlog's default, which logs to stdout at info;
`shutdown` releases the sinks. Logging from a thread after shutdown must be
avoided by ordering, not by locking.

### D6: Record layout

Records use one pattern for both sinks: `[channel] <level> file:line function:
message`, for example
`[gpu] <info> raster.cpp:88 draw_polygon: filled 12 spans`. The channel is the
logger name (`%n`), the level is wrapped in colour markers so only it is
coloured, and the function comes from the `source_loc` passed by the macros. A
lambda's `operator ()`/`operator()` is reported as `lambda`, because the raw
name helps nobody. The file sink formats the same pattern without colour.

## Risks / Trade-offs

- [spdlog adds compile time to every core translation unit that includes
  `log.h`] → the public header has no spdlog includes; only `log.cpp` and
  `log_file_sink.cpp` see them.
- [Exceptions disabled] → `SPDLOG_NO_EXCEPTIONS` makes spdlog abort instead of
  throwing, so a bad format string is a hard failure; format strings are
  compile-time checked by spdlog's template wrapper.
- [/GR- and spdlog headers] → spdlog does not use RTTI; the build verifies it
  under the project flags.
- [File sink flush per record costs a syscall] → logging is a cold path and the
  durability is deliberate; a buffered variant can follow if a hot caller
  appears.
- [Default logger is global] → tests that install sinks must call
  `log::shutdown` so one test does not leak sinks into the next.

## Migration Plan

1. Add the dependency and link it into `psx_core`.
2. Add the log module and sinks; build every target and the test suite.
3. Initialise in the two frontends; leave existing `std::print` calls alone.
4. Convert call sites in later changes, subsystem by subsystem.

Rollback is removing the dependency and the two source files; nothing else
depends on them yet.
