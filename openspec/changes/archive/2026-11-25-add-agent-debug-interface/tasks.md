# Tasks

## 1. Protocol and CLI foundation

- [x] 1.1 Confirm the `DebugTarget` API from `add-lldb-debug-server` and the `DebugState` API from `add-debug-state-inspection` expose the register, memory, breakpoint, run/stop, field, summary, and snapshot data this change needs. If any summary is text-only, consume the shared `DebugState` data first; verify the existing LLDB monitor commands still pass and no device read is duplicated in the client.
- [x] 1.2 Add the agent wire codec: one request per line, simple token parsing with quoted paths, address/count parsing, and a JSON writer with an `ok`/`proto` envelope and structured errors. Verify with `psx2_test` golden tests for success, error, quoting, and oversized values.
- [x] 1.3 Add `--debug-json [ADDR:]PORT` with ephemeral-port support and a ready line printed after the socket is listening. Verify an ephemeral run prints the actual port, a raw client connects, and a second client is refused.
- [x] 1.4 Add the `psx2_dbg` executable with connect, command dispatch, `--json`, `help --json`, `schema`, and the documented exit codes. Verify `psx2_dbg --help`, `psx2_dbg help --json`, and a `state` request against a running headless emulator.

## 2. Inspection and execution control

- [x] 2.1 Implement `state` (including `--subsystem`) and `regs`: compact default state, subsystem views from `DebugState`, ABI register names, CP0, GTE opt-in, and stable JSON field names. Verify with golden responses and a comparison against LLDB at the same breakpoint.
- [x] 2.2 Implement `read` and `write` with the inline size limit, file-output path for larger reads, unmapped-address errors, and side-effect warnings for I/O. Verify a RAM round trip, an oversized-read error, an unmapped read, and an I/O warning.
- [x] 2.3 Implement `bp add`, `bp del`, and `bp list` with stable identifiers, hit counts, enabled state, and stop replies that include the breakpoint identifier. Verify repeated hits, removal by identifier, and a stop response that names the breakpoint.
- [x] 2.4 Implement `step`, `run`, and `run-to` with cycle, frame, and host-time bounds and the fixed stop-reason vocabulary. Verify a breakpoint stop, a step stop, a cycle-limit stop, a frame-limit stop, a timeout stop, and a run-to stop.

## 3. State, disassembly, and visual tools

- [x] 3.1 Implement `fields` over the shared `DebugState` schema: subsystem, path, depth, category, and array-limit filters, returning path, offset, type, size, category, raw value, and decoded value. Verify `fields gpu --depth 1`, `fields spu.voice[3]`, a `guest` filter, an excluded-pointer listing, and a state-block write rejection.
- [x] 3.2 Implement named `snapshot save/list/drop` and `diff` over the shared snapshot data. Verify a full SPU snapshot, a step diff with changed PC/cycle/device fields, omitted unchanged fields, the snapshot bound, and a mismatched-tag error.
- [x] 3.3 Implement `gpu`, `timers`, `dma`, `irq`, `spu`, `cd`, `mdec`, `sio0`, `pad`, `memcard`, `disc`, `bus`, `cache`, and `machine` JSON summaries from the shared structured state. Verify each summary twice with no run in between returns identical state, and that the same stop through LLDB reports the same values.
- [x] 3.4 Add `src/v2/mips_disasm.{h,cpp}` and expose it through `disas` plus an LLDB monitor command. Verify known-word tests for arithmetic, loads/stores, branches with absolute targets, jumps, `nop`, `li`, `move`, and unknown encodings.
- [x] 3.5 Implement `vram hash`, `vram rect`, and `vram dump`, with bounded rectangles and raw little-endian dumps. Verify the hash changes after a VRAM write and a dump's size and bytes match the state-layer region contents.
- [x] 3.6 Implement `screenshot --file` using `gpu_display_row` and `stb_image_write`. Verify the PNG signature, dimensions, a nonempty file, and that the image changes after a visible frame change.
- [x] 3.7 Implement `trace last-pcs N` and `trace device --region <name>` over bounded rings, including entry counts and dropped-entry reporting. Verify the newest PC is present, filtering excludes other regions, and the bound is enforced.

## 4. Session safety and compatibility

- [x] 4.1 Enforce the session rules: halted between commands, one agent client, disconnect while running halts at the next instruction, and an explicit detach leaves a normal run. Verify each case with `psx2_dbg` and a raw socket disconnect.
- [x] 4.2 Add schema/golden tests for the protocol version, stop reasons, error codes, and response shapes. Verify `schema` describes every response family and `psx2_test` fails on an incompatible field rename.
- [x] 4.3 Verify agent/LLDB agreement with two deterministic runs to the same breakpoint, one through RSP and one through the agent endpoint, comparing PC, GPRs, GPUSTAT, timer counters, interrupt state, state-block bytes, and field paths such as `spu.voice[3].env_level` and `cdrom.position_lba`. Verify the values are identical.
- [x] 4.4 Add CLI error handling tests for bad arguments, unknown commands, unmapped reads, oversized reads, and running commands while halted. Verify the JSON error codes and exit codes match the documented contract.

## 5. Documentation and integration

- [x] 5.1 Write `docs/agent-debugging.md` with the protocol contract, JSON schema, field-path/category reference, snapshot/diff workflow, command reference, launch/ready-line workflow, and a cookbook for stall, rendering, register, and breakpoint investigations. Verify every command block runs as written.
- [x] 5.2 Run an end-to-end headless agent session with a PS-EXE or CPU test ROM: launch on an ephemeral port, read the ready line, inspect state, query fields, snapshot/diff a step, add a breakpoint, run, inspect registers, disassemble, request all-subsystem summaries, hash VRAM, write a screenshot, and detach. Record the exact commands and responses in the change notes.
- [x] 5.3 Build and test with `cmake --build --preset x64-windows-rel --target psx2 psx2_dbg psx2_test` and `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`; also run the CPU and PeterLemon suites. Verify all pass.
- [x] 5.4 Verify `--json` output is one JSON object per response with no diagnostics on stdout, no ANSI escapes, and stable key ordering in a scripted session.

## Workflow follow-up

- Implement `add-debug-state-inspection` and `add-lldb-debug-server` before the state/field groups; this change builds on `DebugState` and the shared `DebugTarget`.
- Consume the shared field schema, decoders, and snapshot data instead of reading device fields in the client.
- Commit each task group as soon as it builds and its tests pass, per the repository git rules.
- Archive this change after review and after the debug-state and debug-server changes are archived.
- Optionally add an OpenCode skill that points agents at `docs/agent-debugging.md` and the `psx2_dbg` CLI once the docs are stable.
