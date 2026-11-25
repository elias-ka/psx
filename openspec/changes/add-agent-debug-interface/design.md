# Design

## Context

See `proposal.md` and `specs/platform/agent-debug-interface/spec.md`. This
change sits on top of `add-lldb-debug-server` and
`add-debug-state-inspection`:

- The debug server provides the shared `DebugTarget` view of `Machine`, the
  precise run/stop loop, register/memory mapping, and breakpoints.
- The state layer provides the subsystem region map, sanitized field schema,
  categories, decoders, and snapshots.
- This change must not re-read device fields or duplicate the register table in
  the client. The client is a thin transport; the server owns the emulator view.
- The emulator has no JSON parser, no JSON library, and no `std::string`-heavy
  host layer. v2 forbids exceptions and RTTI and prefers arena storage.
- `TraceDev` already demonstrates the opt-in PC/device sampling pattern, and
  the GPU already exposes display conversion (`gpu_display_row`). `stb_image_write`
  is already vendored for the GPU tests.

## Goals / Non-Goals

**Goals:**

- A deterministic JSON/CLI control surface for agents and CI, using the same
  target model as the LLDB front-end.
- Bounded runs with a small, fixed stop-reason vocabulary.
- Compact, named state; large data goes to files; errors are recoverable.
- Complete field access through the shared schema, with snapshots and diffs.
- Discovery through `help --json` and `schema`.
- A disassembler, trace, VRAM, and screenshot commands that make visual and
  control-flow questions answerable without a human reading LLDB output.

**Non-Goals:**

- An MCP server, HTTP API, or binary protocol. The CLI is the contract; an MCP
  wrapper can be added later without changing the emulator.
- Source symbols/DWARF, watchpoints, save states, reverse debugging.
- Simultaneous LLDB and agent control of one machine in v1. One control
  endpoint is active per run.
- Any emulated behavior change.

## Decisions

### CLI over a line protocol, JSON responses

`psx2_dbg` is a separate executable. The emulator listens on a loopback TCP
socket; the client sends one whitespace-separated request per line and receives
one JSON object per line. The server needs only a JSON writer, not a JSON
parser; the CLI owns argument parsing and quoting. This is much smaller than an
HTTP/JSON-RPC stack and far more stable for an agent than parsing LLDB prose.

The wire grammar is intentionally simple:

```text
state
state --subsystem spu
fields spu.voice[3]
regs --abi
read 0x80123456 64
write 0x80123456 00112233
disas 0x80010000 8
bp add 0x80123456
snapshot save before
run --max-cycles 20000000
snapshot save after
diff before after
gpu
vram hash
screenshot --file C:/tmp/frame.png
```

Paths may be quoted. Addresses are parsed as hex; counts are decimal. The CLI
maps its subcommands to this wire form, so an agent can use the CLI and never
construct the wire request itself. `--json` keeps stdout to one response per
command; human mode pretty-prints the same data.

The alternatives were JSON-RPC (needs a parser and more framing), HTTP (more
surface area and port/path handling), and MCP as the primary protocol (useful
but not universal; it can wrap the CLI later). The line protocol is the
smallest contract that is still inspectable in a transcript.

### Versioned response schema

Every response is a JSON object with `ok` and `proto` fields. Success payloads
put their data under the command name or a small stable shape; errors carry
`code`, `message`, and an optional `hint`. The stop-reason vocabulary is fixed:
`breakpoint`, `step`, `cycle_limit`, `frame_limit`, `timeout`, `interrupt`,
`detached`, `error`.

The schema is versioned (`proto: 1`) and described by a `schema` command.
`help --json` lists every command, its arguments, and an example. Golden tests
freeze representative responses so an accidental rename is caught before it
reaches an agent.

### One control endpoint per run

`--debug-json [ADDR:]PORT` enables the agent endpoint; `--debug-server` enables
the RSP endpoint. v1 allows one of them per run, because both front-ends would
otherwise contend for the single halt/resume state. The underlying
`DebugTarget` is shared, so enabling both later is a transport-multiplexing
change, not a second debugger. The choice keeps the session state machine
simple and the failure modes obvious.

### Bounded runs are the default

`run` and `run-to` require a bound: `--max-cycles`, `--max-frames`, or
`--timeout-ms`. The server uses a default cycle bound and a default host timeout
when the agent gives none, so a command cannot hang a tool call. `step` takes a
count and bounds it too. Every run returns with the machine halted and reports
the stop reason, PC, cycles run, frames run, and (for breakpoints) the
breakpoint identifier.

The timeout is a host-time check, sampled every few thousand instructions; it
does not affect emulated timing. The cycle bound is exact: the loop stops after
the instruction that crosses the budget and reports the actual count. The
client disconnect case is handled by the same loop: if the socket closes, halt
at the next instruction and keep the machine there.

### Compact state and named registers

`state` is a summary, not a full dump: halt reason, PC, cycles, frame, scanline,
GPU status and display enable, and interrupt stat/mask. `regs` returns the GPRs
by ABI name (`zero`, `at`, `v0`..`v1`, `a0`..`a3`, `t0`..`t9`, `s0`..`s7`,
`k0`, `k1`, `gp`, `sp`, `fp`, `ra`) with raw indices available. CP0 is included;
GTE is opt-in. The LLDB front-end shows the same underlying values, so the
"agent and LLDB agree" requirement is structural, not a synchronization task.

### Field access is shared, rendering is per front-end

`DebugState` owns the schema, sanitized mirrors, categories, decoders, and
snapshots. The RSP monitor renders them as text; the agent server renders them
as JSON. The client never reads a device field directly.

`fields` is the general access path: subsystem, path, depth, category, and array
limit. `state --subsystem` is a compact summary view over the same schema, and
the per-subsystem commands (`gpu`, `timers`, `spu`, `sio0`, `pad`, `memcard`,
`disc`, ...) are convenience wrappers over schema paths plus the shared
decoders. This makes the "agent and LLDB agree" requirement structural: both
read the same mirror and the same decoder table.

The agent default is the `guest` category, so scheduler cursors and code-cache
internals do not clutter a game-debugging session. `--category emulator` or an
unfiltered query reaches them. Excluded pointers are listed with a reason and
read as zero; raw state blocks are read-only, while guest memory and the live
VRAM/SPU storage keep their existing access rules.

### Snapshots and diffs are first-class commands

`snapshot save NAME` captures the selected subsystems through `DebugState`,
which owns the compact field-order snapshot and its schema/build tag. The agent
server stores a bounded number of named snapshots in its arena (for example
four); `snapshot list` and `snapshot drop` manage them. `diff A B` walks the
same schema and returns changed paths with before and after values; equal fields
are omitted. Mismatched tags are rejected. The CLI can also write a snapshot to
a file for a later comparison, but the in-server form is the normal agent
workflow.

### Reads are bounded and carry side-effect metadata

`read` returns at most a documented inline size (4 KiB). Larger requests are
rejected with a hint to use a file output. The response includes the address
range and a side-effect flag for I/O ranges. Writes are always explicit and
require a halted target. I/O uses guest bus semantics; the safe device views
are the summary commands, not speculative I/O reads. The server does not add a
peek path in this change.

### Disassembly is a display-only R3000 subset

`mips_disasm` decodes the MIPS I instruction subset the emulator already
executes. It reuses the operand-field decoder, formats ABI register names and
absolute branch/jump targets, and emits a few readable pseudo-instructions
(`nop`, `li`, `move`, `b`, `bal`). Unknown or coprocessor encodings print
`.word 0x...` rather than guessing. It is not a validator and does not affect
execution. The same formatter is available to the RSP front-end as a monitor
command, filling the gap left by the Windows LLDB build's missing MIPS
disassembler. Unit tests use a table of known words and expected text.

### Trace is a bounded, opt-in ring

The trace is off by default. When enabled, the debug loop records the PC after
each step into a fixed ring, and the existing `machine_trace_access` hook point
records device accesses into a second ring. Both rings report the entry count,
the newest entry, and whether older entries were dropped. The trace is owned by
the debug server's arena and costs a pointer test when off. A filtered query
(`trace device --region gpu`) walks the ring and returns only matching entries;
no file or parser is involved.

### Visual state goes to files

`screenshot --file PATH` allocates a scratch ARGB buffer, calls
`gpu_display_area` and `gpu_display_row`, and writes a PNG with
`stb_image_write`. `vram hash` computes a 64-bit FNV-1a over the 1 MiB VRAM
region; `vram rect` returns at most a bounded pixel rectangle; `vram dump`
writes the raw little-endian halfwords. The response contains the path,
dimensions, byte count, and hash where applicable, never a megabyte of JSON.
The PNG path is the multimodal path for an agent; the hash is the cheap
comparison path.

### Ready line and launch shape

`--debug-json 127.0.0.1:0` binds an ephemeral port and prints one JSON event
after the socket is listening:

```json
{"event":"debug-ready","transport":"json","port":54321}
```

The line is flushed before the loop waits for a client, so an agent can launch
`psx2` in the background, read the line, and connect. `--debug-wait` and
`--break-at-entry` come from the debug-server change. The CLI never prompts and
uses exit code 0 for success, 1 for a command error, and 2 for a connection
error.

### Buffers and lifetimes

The server owns a fixed request line buffer and a response buffer in the debug
server's arena; the CLI owns a stack request buffer and an arena for its
response. Screenshots and VRAM dumps use a scratch arena that is released after
the write. No command allocates persistent state or uses exceptions/RTTI.
`std::format`/`std::print` are confined to the CLI's human rendering and cold
error paths.

### Test strategy

Protocol codec and JSON writer tests live in `psx2_test` with golden responses.
Field-query rendering gets golden tests for paths, categories, and excluded
fields. The disassembler gets a known-word table test. Screenshot tests check
the PNG signature and dimensions, not pixel-by-pixel rendering. The integration
check launches a headless emulator with a test ROM, uses `psx2_dbg` to read
state, query fields, snapshot/diff a step, breakpoint, disassemble, request
all-subsystem summaries, hash VRAM, and write a screenshot. Hardware behavior
stays validated by the existing ROM suites; no new CPU/bus/machine unit tests.

## Risks / Trade-offs

- [A chatty schema can blow an agent's context] → summaries by default, strict
  inline read limits, file outputs, and `--full`/explicit detail flags.
- [The agent and LLDB views drift] → share `DebugState` mirrors, schema, and
  decoders and add a cross-front-end agreement scenario; never read device
  fields in the client.
- [The state layer lands after this change] → state/regs/run/breakpoints and
  guest memory do not depend on it; gate `fields`, snapshots, and the
  all-subsystem views until `add-debug-state-inspection` is available.
- [Raw state blocks are read-only] → writes target guest memory and live
  VRAM/SPU storage only; a state-block write returns a clear error.
- [A run with no bound can hang a tool call] → default cycle and host-time
  bounds; fixed stop reasons; disconnect halts the machine.
- [The disassembler is incomplete or wrong] → display-only subset, unknown
  encodings as `.word`, known-word tests, and no use in execution.
- [Screenshot/VRAM commands write large files] → explicit paths, size limits,
  and a documented scratch location; the CLI reports the path and hash.
- [One endpoint per run prevents LLDB and an agent at the same time] → accepted
  for v1; both use the same target layer, so multiplexing is additive later.
- [Protocol field names become a compatibility burden] → `proto: 1`, `schema`,
  and golden tests; changes require a version bump.
- [The Windows LLDB install needs its Python runtime on PATH] → document it as
  an environment note; the agent CLI does not depend on LLDB.

## Migration Plan

This change depends on `add-lldb-debug-server` and
`add-debug-state-inspection` and is additive. It adds a new executable and an
opt-in endpoint; normal runs, the RSP endpoint, and emulated behavior are
unchanged. The state layer should land before the field/snapshot commands; the
inspection/run/bounded-run core can be developed against the debug server first.
Rollback is removing the endpoint, the client target, and the new files. The
protocol starts at version 1; incompatible field changes require a new version
and a schema update.

## Open Questions

The MCP wrapper is deliberately deferred. Its tool names and argument mapping
can be designed against the stable CLI/schema later without changing this
change's approach or tasks.
