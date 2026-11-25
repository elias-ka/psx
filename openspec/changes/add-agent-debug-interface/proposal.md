# Proposal

## Why

The LLDB front-end is a good debugger for a human, but an LLM agent or a CI
script should not have to drive an interactive LLDB session or parse its prose.
Those clients need a small, deterministic, machine-readable surface: bounded
runs, JSON state, stable stop reasons, compact summaries, and recoverable
errors. This change adds that layer on the same `DebugTarget` core and
`DebugState` view introduced by the debug-server and debug-state changes, so
the front-ends cannot drift.

## What Changes

- Add `psx2_dbg`, a command-line client that speaks a line-oriented localhost
  debug protocol and prints JSON (`--json`) or a compact human view.
- Add agent commands: `state` (with `--subsystem`), `fields`, `regs`, `read`,
  `write`, `disas`, `step`, `run`, `run-to`, `bp`, `snapshot`, `diff`, `gpu`,
  `timers`, `dma`, `irq`, `spu`, `cd`, `mdec`, `sio0`, `pad`, `memcard`,
  `disc`, `bus`, `cache`, `vram`, `screenshot`, `trace`, `help`, `schema`,
  and `detach`.
- Expose the shared debug state layer: every non-pointer field is queryable by
  path, with categories, decoded status fields, snapshots, and diffs. Raw state
  blocks are read-only; guest memory and I/O keep their existing access.
- Make every run bounded and explicit: `--max-cycles`, `--max-frames`, and
  `--timeout-ms`. Return one fixed stop reason: `breakpoint`, `step`,
  `cycle_limit`, `frame_limit`, `timeout`, `interrupt`, `detached`, or `error`.
- Make responses compact and safe: summaries by default, ABI register names,
  decoded device fields, read limits, large data written to files (VRAM dumps,
  PNG screenshots), and side-effect warnings for I/O reads.
- Add a stable response schema (`proto: 1`), structured errors with codes and
  hints, `help --json` / `schema` discovery, and an optional session transcript.
- Add a small R3000 disassembler in the emulator so `disas` and a future
  `monitor disas` work even when LLDB has no MIPS backend.
- Add a last-PC ring and a filtered device/GPU trace query over the same data
  `TraceDev` already collects.
- Add `--debug-json [ADDR:]PORT` with ephemeral-port support and a
  machine-readable ready line, so an agent can launch `psx2` in the background,
  discover the port, and connect.
- Provide an agent cookbook: launch, attach, inspect, breakpoint, bounded run,
  disassemble, screenshot, detach.
- Explicitly out of scope: an MCP server (a thin wrapper can be added later),
  source-level symbols, watchpoints, save states, reverse debugging, a scheduled
  fast continue, and a UI.

## Capabilities

### New Capabilities

- `platform/agent-debug-interface`: machine-readable, bounded debug control for
  agents and scripts, sharing the debug server's target model.

### Modified Capabilities

- None. This change adds a host-side interface; emulated behavior is unchanged.

## Impact

- New `src/v2/debug_client.cpp`, shared protocol/codec files,
  `src/v2/mips_disasm.{h,cpp}`, and the agent-facing command layer.
  `CMakeLists.txt` adds the `psx2_dbg` target. Screenshots use
  `stb_image_write` from the already-vendored `externals/stb`.
- Reuses `DebugTarget` from `add-lldb-debug-server` and `DebugState` from
  `add-debug-state-inspection`; it must not duplicate the register, memory,
  breakpoint, device, or field mapping.
- Docs: `docs/agent-debugging.md` with the protocol, JSON schema, and cookbook.
- No emulated behavior change. Hardware references: `ps1_docs/system/iomap.md`,
  `ps1_docs/gpu/status-register.md`, `ps1_docs/system/timers.md`, and
  `ps1_docs/cpu/cpuspecifications.md`.

Dependencies: `add-lldb-debug-server` for the shared `DebugTarget` and run/stop
model, and `add-debug-state-inspection` for the field schema, state regions,
decoded fields, and snapshots.
