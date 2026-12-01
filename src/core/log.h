#pragma once

#include "base.h"

#include <format>
#include <utility>

// One logging entry point for every target. The public header deliberately
// includes no spdlog header: only log.cpp and log_file_sink.* see the library.
//
//   LOG_INFO(psx::log::Channel::Cdrom, "mounted disc: {}", path);
//
// The level check happens before formatting, so a filtered record costs one
// table lookup and formats nothing.

namespace psx {
namespace log {

enum class Level : u8 {
    Trace,
    Debug,
    Info,
    Warning,
    Error,
    Critical,
    Off,
};

// One channel per emulated subsystem. Append new subsystems before Count.
enum class Channel : u8 {
    Core,
    Cpu,
    Bus,
    Dma,
    Gpu,
    Spu,
    Cdrom,
    Disc,
    Mdec,
    Gte,
    Sio0,
    Sio1,
    Pad,
    Card,
    Timers,
    Interrupts,
    Machine,
    Jit,
    Host,
    Shell,
    Count,
};

struct SourceLoc {
    char const* file;
    u32 line;
    char const* function;
};

char const* channel_name(Channel channel);
char const* level_name(Level level);

// Installs the coloured console sink and sets every channel to `level`.
void init(Level level = Level::Info);

// Flushes and releases the sinks. Logging after this is a no-op until init.
void shutdown();

// Sets the default for every channel.
void set_level(Level level);

// Overrides one channel; the rest keep their current level.
void set_level(Channel channel, Level level);

// Appends the same records to `path`, without colour. `max_bytes` of 0 means
// unlimited; at the cap the file is emptied and keeps the newest records.
[[nodiscard]] bool add_file_sink(Str path, u64 max_bytes = 0);

[[nodiscard]] bool enabled(Channel channel, Level level);

// Writes an already formatted message.
void write(Channel channel, Level level, SourceLoc loc, Str message);

template <typename... Args>
void write(Channel channel, Level level, SourceLoc loc, std::format_string<Args...> fmt,
           Args&&... args) {
    if (!enabled(channel, level)) {
        return;
    }
    char buffer[1024];
    auto result = std::format_to_n(buffer, sizeof(buffer) - 1, fmt, std::forward<Args>(args)...);
    write(channel, level, loc, Str{buffer, (iz)result.size});
}

} // namespace log
} // namespace psx

#define LOG_TRACE(channel, ...)                                                                    \
    ::psx::log::write((channel), ::psx::log::Level::Trace,                                         \
                      ::psx::log::SourceLoc{__FILE__, __LINE__, __func__}, __VA_ARGS__)
#define LOG_DEBUG(channel, ...)                                                                    \
    ::psx::log::write((channel), ::psx::log::Level::Debug,                                         \
                      ::psx::log::SourceLoc{__FILE__, __LINE__, __func__}, __VA_ARGS__)
#define LOG_INFO(channel, ...)                                                                     \
    ::psx::log::write((channel), ::psx::log::Level::Info,                                          \
                      ::psx::log::SourceLoc{__FILE__, __LINE__, __func__}, __VA_ARGS__)
#define LOG_WARNING(channel, ...)                                                                  \
    ::psx::log::write((channel), ::psx::log::Level::Warning,                                       \
                      ::psx::log::SourceLoc{__FILE__, __LINE__, __func__}, __VA_ARGS__)
#define LOG_ERROR(channel, ...)                                                                    \
    ::psx::log::write((channel), ::psx::log::Level::Error,                                         \
                      ::psx::log::SourceLoc{__FILE__, __LINE__, __func__}, __VA_ARGS__)
#define LOG_CRITICAL(channel, ...)                                                                 \
    ::psx::log::write((channel), ::psx::log::Level::Critical,                                      \
                      ::psx::log::SourceLoc{__FILE__, __LINE__, __func__}, __VA_ARGS__)
