#pragma once

#include "base.h"
#include "host_frontend.h"

struct DebugServer;
struct Machine;

struct SessionConfig {
  Machine* machine = nullptr;
  DebugServer* debug = nullptr;
  HostFrontend host{};

  // Empty when no PS-EXE is sideloaded. `sideload_pending` means the BIOS
  // must boot to the hook before the image is loaded.
  Str exe_data;
  bool sideload_pending = false;

  bool precise = false;
  bool break_at_entry = false;

  // One-shot tag/VRAM dump for the requested field. Empty path disables it.
  Str tag_dump_path;
  u32 tag_dump_field = 0;
};

struct SessionResult {
  bool ok = true;
  u64 fields = 0;
};

// Loads a PS-EXE into the machine and prints its entry point. Used by the
// direct host-EXE path and by the scheduled sideload hook.
[[nodiscard]] bool session_apply_sideload(Machine* machine, Str exe_data,
                                          DebugServer* debug,
                                          bool break_at_entry);

// Runs boot, sideload handoff, TTY polling, and the field loop until the host
// stops or a sideload fails.
SessionResult session_run(SessionConfig const& config);
