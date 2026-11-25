# Proposal

## Why

psx2 has no way to inspect or control the guest while it runs. The only
observability is after-the-fact trace files (`--trace-dev`, `--trace-gpu`) and
TTY output, so finding a stall, a bad register, or a wrong frame means reading a
large trace and guessing. The v2 runtime change explicitly leaves a GDB stub out
of scope, so this change adds the missing runtime control surface: an opt-in
GDB Remote Serial Protocol server that LLDB and GDB can attach to, inspect, set
breakpoints on, and single-step deterministically over the shared debug state
layer.

## What Changes

- Add an opt-in debug server to `psx2` (`--debug-server [ADDR:]PORT`) that
  speaks the GDB Remote Serial Protocol over a local TCP socket. It accepts one
  client at a time and binds to localhost by default.
- Add execution control: attach, halt, continue, single-step, PC breakpoints
  (`Z0`/`z0`), interrupt (`0x03`), and detach. Provide the stop replies,
  thread/process info, and target description LLDB needs.
- Publish CPU registers through `target.xml` and `qRegisterInfo`: the 32 GPRs,
  HI/LO, PC, CP0 (`SR`, `CAUSE`, `EPC`, `BADVADDR`, `PRID`), and the GTE
  data/control registers. Support register writes through `G`/`P` where the
  write is safe.
- Expose guest memory through `m`/`M`/`X`: main RAM and its mirrors, BIOS,
  scratchpad, and memory-mapped I/O. Route the shared debug state map
  (subsystem state blocks, VRAM, SPU RAM, memory-card data, and MDEC buffers)
  through the `platform/debug-state` layer; keep VRAM and SPU RAM writes
  available through the RSP memory path.
- Add `qRcmd` monitor commands for the shared state layer (`monitor fields` and
  per-subsystem field queries) plus curated summaries for every subsystem,
  decoded from the emulator's own state rather than from side-effecting register
  reads.
- Add `--debug-wait` (halt before the first instruction until a client connects)
  and `--break-at-entry` (stop at the PS-EXE or disc boot entry after sideload).
- Keep the debug loop on the existing precise `machine_step` path. Do not
  interleave it with the scheduled `machine_run` path; debug mode pays the
  precise-path cost.
- Explicitly out of scope: v1 emulator changes; BIOS HLE; hardware
  breakpoint/watchpoint registers; data watchpoints; save states; source-level
  DWARF/symbol loading; MIPS disassembly inside LLDB (the Windows LLVM 23 build
  has no MIPS backend); a scheduled fast continue; a debugger UI; and remote
  access beyond a localhost socket.

## Capabilities

### New Capabilities

- `platform/debug-server`: an opt-in GDB Remote Serial Protocol server for
  execution control, register/memory access, and device state inspection.

### Modified Capabilities

- None. Emulated behavior and the existing host loop are unchanged. The debug
  server is additive and disabled by default.

## Impact

- New `src/v2/debug_target.{h,cpp}`, `src/v2/rsp.{h,cpp}`, and
  `src/v2/debug_server.{h,cpp}`. `src/v2/main.cpp` gains the flags and the
  debug-aware run loop; `src/v2/frontend_sdl.*` changes only if the worker needs
  a separate debug run entry point.
- Consumes `DebugState` from `add-debug-state-inspection` for the state blocks,
  buffer regions, field queries, sanitized mirrors, and snapshot data; the RSP
  front-end does not read device fields directly.
- A small socket API in `src/v2/base.h`, implemented in `win32_base.cpp` and
  `posix_base.cpp`. CMake links `ws2_32` on Windows.
- No device semantics change. Hardware references: `ps1_docs/system/iomap.md`
  (I/O map), `ps1_docs/cpu/cpuspecifications.md` (CPU and CP0),
  `ps1_docs/gpu/status-register.md` (GPUSTAT), `ps1_docs/system/timers.md`
  (timer registers), `ps1_docs/spu/soundprocessingunitspu.md` (SPU registers),
  and `ps1_docs/cdr/` (CD state).
- Documentation: a debugging page with the LLDB attach recipe and the local
  Windows LLDB/Python note.

Dependencies: `add-debug-state-inspection` for the shared state regions,
sanitized field schema, and snapshot data. The socket layer, register mapping,
and precise run loop remain local to psx2.
