# Design

## Context

See `proposal.md` for motivation and `specs/platform/debug-server/spec.md` for
the behavior contract. The relevant current state:

- `machine_step()` executes one instruction and advances every device by that
  instruction's cycles. `cpu_step()` leaves `cpu.pc` as the next fetch address
  and `cpu.current_pc` as the instruction just executed
  (`src/v2/machine.cpp`, `src/v2/cpu.cpp`).
- `machine_run()` is the scheduled block path. Its own header says the two
  paths must not be interleaved on one machine (`src/v2/machine.h`).
- Windowed mode runs the machine on a worker thread with the host loop on the
  main thread (`src/v2/frontend_sdl.*`). Headless mode is single-threaded.
- v2 forbids exceptions and RTTI and uses arena memory. The platform layer is
  in `win32_base.cpp` / `posix_base.cpp`.
- The shared debug state layer from `add-debug-state-inspection` owns the
  subsystem region map, sanitized mirrors, field schema, decoders, and
  snapshots. This change is an RSP front-end over that layer, not a second
  device-state implementation.
- The installed Windows LLDB is LLVM 23.1.6. That build has no MIPS backend or
  `ABISysV_mips`, so MIPS disassembly and ABI unwinding are unavailable, but
  the gdb-remote register context is built from the target description and does
  not require the MIPS ABI. Register/memory/step/breakpoint support is still
  viable; this must be confirmed by the first task.
- The local `lldb.exe` crashes at startup unless its Python runtime DLL is on
  `PATH`; that is an environment note for the docs, not a code change.

## Goals / Non-Goals

**Goals:**

- A small, opt-in RSP server that LLDB can attach to over loopback and use for
  registers, memory, breakpoints, stepping, and field-level device inspection.
- A shared target layer that the later agent interface can reuse without
  duplicating register, memory, device, or field mapping.
- Deterministic debug timing: one `machine_step` per guest instruction, no
  scheduled-path interaction.

**Non-Goals:**

- Scheduled fast continue, data watchpoints, save states, source symbols.
- MIPS disassembly inside LLDB. The agent change adds an emulator-side
  disassembler; this change only needs raw memory and register access.
- Hardware debug registers, BIOS HLE, or any v1 emulator change.
- Authentication, remote exposure, or multi-client coordination.

## Decisions

### Talk RSP, not a private protocol

The server implements the GDB Remote Serial Protocol directly. This is the only
protocol LLDB's `gdb-remote` speaks, it also works with GDB, and it avoids
depending on liblldb or an LLDB plugin. The alternative, a private protocol,
would require an LLDB Python or native plugin and would not help GDB users.

### Advertise `mipsel`, and provide both target description paths

Report `arch:mipsel`, a 32-bit little-endian triple, and `ptrsize:4`. Do not
report `mips` (which implies big-endian). Provide `qXfer:features:read:
target.xml` for GDB and LLDB, plus the `qRegisterInfo` fallback for LLDB builds
whose XML support is disabled. Both are generated from one register table, so
the `g` packet layout, the XML register order, and the fallback offsets cannot
drift. Mark `pc` with `generic="pc"` and `r29` with `generic="sp"`.

The installed LLDB build has no MIPS ABI plugin, but `ProcessGDBRemote` only
uses an ABI to augment remote register info; the register context itself comes
from the remote description. The first task is a minimal end-to-end spike that
proves LLDB 23 accepts `mipsel` and shows registers. If it does not, the
fallback is to advertise a supported 32-bit architecture with the same custom
register description and document that LLDB disassembly and ABI features are
unavailable; the decision point belongs to that spike, before the rest is built.

### Debug on the precise path, never the scheduled path

The debug loop uses `machine_step` exclusively:

```text
while running:
    if breakpoint_at(cpu.pc): halt and report
    machine_step()
    poll socket for 0x03
    present a frame if one is ready
```

A breakpoint is checked against `cpu.pc`, which is the next instruction to
fetch. A breakpoint in a delay slot therefore stops before the slot, with the
branch's delay state intact. Single-step is exactly one `machine_step`.
Continuing is a loop of `machine_step` calls. `machine_run` is never called in
a debug session, so the scheduler cursors and the per-step device updates cannot
double-count time. The cost is throughput; that is acceptable for an opt-in
debug run and matches the existing `--precise` path.

This also means `--debug-server` forces precise execution from launch. Attaching
mid-run to a scheduled session is not supported in this change. A future change
can add an explicit scheduler flush at the transition if fast attach becomes a
requirement.

### Put the debug loop in the existing host loop

In windowed mode, the debug loop lives in the worker thread. The main thread
keeps pumping events, and the worker calls the existing capture/pace helpers
when a field completes. While halted, the worker polls the socket with a short
timeout so window close and `frontend_running` are still observed. In headless
mode the same loop runs on the calling thread. The debug server is created
before the worker starts and destroyed after it joins.

The server listens on `127.0.0.1` by default and accepts one client. A second
connection is closed. `--debug-server [ADDR:]PORT` enables it; a bind failure is
reported and aborts the run, matching the existing trace-open behavior.
`--debug-wait` keeps the loop from stepping until the first client connects.
`--break-at-entry` inserts a one-shot breakpoint at the loaded PS-EXE or disc
boot entry after sideload; the existing sideload path already knows the entry.

If the client connection ends during a run, the loop halts before the next
instruction rather than leaving the machine running unattended. An explicit
detach resumes the machine, except in wait mode where it stays halted for the
next client.

### One register table drives everything

The register table is a static array of descriptors: name, optional ABI
alternate name, bit width, byte offset in the `g` packet, register set, and
optional generic role. The order is:

```text
r0..r31, lo, hi, pc, sr, badvaddr, cause, epc, prid, gte_data[0..31], gte_ctrl[0..31]
```

The `g` packet, `G`, `p`/`P`, `target.xml`, and `qRegisterInfo` all walk this
table. GPRs and CP0 are read directly from `Cpu`. GTE data/control use the
existing `gte_read_data` / `gte_read_control` and write helpers, so the packed
GTE register layout stays in one place. CP0 is limited to the five documented
registers; the rest of `cop0[]` is not advertised.

Register writes are applied before the next instruction. A write to `r0` is
ignored. A write to `pc` sets `cpu.pc`, sets `cpu.next_pc = pc + 4`, and clears
`delay_next`, `in_delay_slot`, and the pending-load state, so the next fetch
starts a fresh sequence. Writing `sr` also refreshes the interrupt pending state.
These rules are documented because writing PC while stopped in a delay slot is
otherwise ambiguous.

### Memory is the guest bus, plus the shared debug state map

`m`/`M`/`X` handle byte-granular accesses. Main RAM and mirrors, BIOS, and
scratchpad use direct storage. I/O goes through the normal bus path, so reads
and writes have the same side effects as guest accesses; the state layer exists
for side-effect-free inspection. The server does not invent a second I/O
behavior.

The shared state layer defines the subsystem state blocks and the VRAM, SPU RAM,
memory-card, and MDEC buffer addresses. The RSP memory path routes reads in
those ranges to `DebugState`; state blocks are read-only and reject writes.
VRAM and SPU RAM remain writable through the RSP path because they are live
storage the emulator uses, not sanitized mirrors. The server does not hardcode a
second copy of those addresses.

The RSP `PacketSize` is advertised as `0x4000`. Requests larger than the packet
buffer, or addresses outside the map, return an error packet rather than
truncated data. RSP binary escaping is handled for `X`; no other packet needs
escaping.

### Monitor commands render the shared state layer

`qRcmd` commands are front-ends over `DebugState`: `fields` (path, depth,
category, array limit), `state` (subsystem summary), `help`, and curated
per-subsystem summaries for machine, bus, cache, CPU, GPU, timers, DMA,
interrupts, SPU, CD-ROM, MDEC, SIO0/pad, memory card, disc, and GTE. The server never calls
`gpu_read`, `spu_read`, `cdrom_read`, or another device handler for a summary,
so GPUREAD, the CD/SPU FIFOs, and other side-effecting registers stay untouched.
The text is sent through `O` packets (hex-encoded console output), followed by
`OK`, which LLDB's monitor command displays as decoded output and GDB also
handles. Unknown commands return an error.

`monitor fields gpu.status` and `monitor fields spu.voice[3]` use the same
schema paths, offsets, categories, and decoders as the agent interface, so the
two front-ends cannot disagree. The GPU, timer, DMA, SPU, CD-ROM, SIO0/pad,
memory-card, and disc summaries come from the shared decoders rather than
per-front-end formatting. References: `ps1_docs/gpu/status-register.md`,
`ps1_docs/system/timers.md`, `ps1_docs/system/iomap.md`,
`ps1_docs/spu/soundprocessingunitspu.md`, `ps1_docs/cdr/`,
`ps1_docs/cpu/mdec/`, and `ps1_docs/sio/`.

### Sockets live in the platform layer

`base.h` gains an opaque socket handle and six operations: listen, accept,
receive, send, poll, and close. `win32_base.cpp` implements them with Winsock2
and a one-time `WSAStartup`; `posix_base.cpp` uses POSIX sockets and avoids
`SIGPIPE` on send. The debug server never includes OS headers. CMake links
`ws2_32` on Windows. All sockets are non-blocking for the run loop and use a
short `select`/poll timeout so window shutdown cannot hang.

### Arena ownership and fixed limits

`DebugServer` is allocated from the machine's persistent arena and holds a
fixed packet buffer, a fixed response buffer, a breakpoint array, and a `Str`
for the XML. The XML is built once at startup. No packet or register access
allocates. `std::print`/`std::format` are confined to the cold monitor-output
path. Breakpoints are a fixed array (64 entries); adding beyond the limit
returns an error. The server is destroyed with the machine. It holds a pointer
to the machine-owned `DebugState` and does not own the state mirrors or
snapshots.

### Test strategy

The RSP codec (checksum, framing, hex, unescape, chunked `qXfer`) and the
register table/XML generation are library code and get unit tests in
`psx2_test`. The integration check is a real headless run: start a PS-EXE or the
CPU test ROM, attach LLDB, read registers, read BIOS/RAM, set a breakpoint,
continue, step, inspect `monitor fields` plus the GPU/timer/all-subsystem
summaries, and detach. The state layer's schema/mirror tests live in
`add-debug-state-inspection`. Per the project rules, there are no new
CPU/bus/machine unit tests; the existing ROMs are the hardware validation.

## Risks / Trade-offs

- [This Windows LLDB may reject a MIPS remote target] → Make the minimal RSP
  spike the first task. If `mipsel` fails, fall back to a supported 32-bit
  architecture with the custom register description and document the missing
  MIPS ABI/disassembly. Do not build the rest before this is known.
- [Precise execution is slower than the scheduled path] → Accept it for an
  opt-in debug session; the flag is off in normal runs. A scheduled fast
  continue is a separate change.
- [Some I/O reads perturb the guest] → Use bus semantics, document it, and
  provide side-effect-free state-layer summaries. A peek path can be added later.
- [The shared state layer is not ready when this change lands] → The RSP spike,
  registers, guest memory, and breakpoints do not depend on it; enable the
  field/state commands only after the state layer is available.
- [State blocks and guest memory have different write rules] → Route state
  reads through `DebugState`, allow writes only to guest memory and the live
  VRAM/SPU storage, and reject state-block writes. Document the distinction.
- [A blocked socket can stall window shutdown] → Use non-blocking/select with
  short timeouts and check the frontend run flag every iteration.
- [Fixed packet limits reject large reads] → Advertise the real `PacketSize` and
  let LLDB split reads across packets; cap the response buffer accordingly.
- [Register writes in a delay slot are ambiguous] → Define PC writes as a fresh
  fetch and ignore `r0` writes; document the behavior in the debugging page.
- [The debug server is unauthenticated] → Bind to `127.0.0.1` by default and
  accept one client. Remote binding is an explicit opt-in and is documented as
  untrusted.

## Migration Plan

This is additive and opt-in. There is no emulated state or file format
migration. Existing traces, runners, and normal runs are unchanged. Removing
the flag and the new files is a complete rollback. The one behavioral boundary
is that `--debug-server` selects the precise execution path for the session;
that is intentional and documented. The full field/state views require
`add-debug-state-inspection`; without it the RSP server still provides
registers, guest memory, breakpoints, stepping, and the curated summaries it
can read directly.

## Open Questions

None. The LLDB acceptance check is the first implementation task, not a
deferred design question; its outcome determines the fallback described above.
