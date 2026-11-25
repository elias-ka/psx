# Tasks

## 1. RSP spike and transport

- [ ] 1.1 Add the RSP codec in `src/v2/rsp.{h,cpp}`: `$...#xx` framing, checksum, acknowledgement/no-ack mode, hex encode/decode, binary unescape, and chunked `qXfer` reads. Verify with `psx2_test` codec tests covering checksums, no-ack mode, `X` escaping, and `m`/`l` chunks.
- [ ] 1.2 Add the platform socket API in `base.h` and implement it in `win32_base.cpp` and `posix_base.cpp` (listen, accept, receive, send, poll, close). Verify a loopback listener accepts a connection with `psx2 --debug-server 0`, and confirm the build links `ws2_32` on Windows.
- [ ] 1.3 Implement the minimal LLDB spike: listener, `?`, `qSupported`, `qHostInfo`/`qProcessInfo`, `target.xml`, `g`, `m`, `c`, `s`, and `Z0`. Verify `lldb --no-lldbinit -o "gdb-remote 127.0.0.1:<port>"` shows `mipsel` registers, reads memory, sets a breakpoint, and steps. Record the outcome: if LLDB rejects `mipsel`, apply the documented fallback before continuing.
- [ ] 1.4 Add `psx2_test` coverage for target description generation and the register-table layout so XML register order, `g` packet offsets, and `qRegisterInfo` offsets cannot diverge. Verify the test fails if a register offset or name is changed independently.

## 2. Registers, memory, and breakpoints

- [ ] 2.1 Implement the shared register table and expose GPRs, HI/LO, PC, CP0 (`SR`, `CAUSE`, `EPC`, `BADVADDR`, `PRID`), and GTE data/control registers through `g`, `G`, `p`, `P`, `target.xml`, and `qRegisterInfo`. Verify with `psx2_test` layout tests and a manual LLDB `register read`.
- [ ] 2.2 Implement register-write semantics: ignore writes to `r0`, apply GPR/CP0 writes before the next instruction, refresh interrupt state after `SR` writes, and treat a PC write as a fresh fetch that clears delay-slot and pending-load state. Verify with LLDB `register write` followed by `step` and `register read`.
- [ ] 2.3 Implement `m`, `M`, and `X` for RAM and mirrors, BIOS, scratchpad, and memory-mapped I/O, with byte-granular access and errors for unmapped addresses. Verify against an LLDB `memory read`/`memory write` session and a RAM round-trip check.
- [ ] 2.4 Add the shared debug state map: route the subsystem state blocks and the VRAM, SPU RAM, memory-card, and MDEC buffer regions through `DebugState`. Verify reads match live state, state-block writes are rejected, and VRAM/SPU writes change the next frame or sample.
- [ ] 2.5 Implement PC breakpoints with `Z0`/`z0`, a fixed 64-entry table, stop-before-execution semantics, and breakpoint persistence across continues. Verify hit, ignore-once-on-resume, clear, and repeated-hit scenarios through LLDB.
- [ ] 2.6 Implement continue, single-step, and interrupt (`0x03`) with a single-thread stop reply and `swbreak` annotation. Verify one step advances exactly one instruction, continue stops at a breakpoint, and interrupt halts a running target.

## 3. Host integration and lifecycle

- [ ] 3.1 Add the debug run loop for headless mode using only `machine_step`; do not call `machine_run` in a debug session. Verify a headless PS-EXE run can be halted, stepped, resumed, and detached without changing device timing.
- [ ] 3.2 Integrate the debug loop with the windowed worker so the main thread keeps pumping events and presenting frames while the worker is running or halted. Verify the window stays responsive while stopped, and closing it joins the worker and exits cleanly.
- [ ] 3.3 Add `--debug-server [ADDR:]PORT`, `--debug-wait`, and `--break-at-entry` to `psx2`. Verify wait mode executes no guest instruction before the first client, and entry mode stops at the loaded PS-EXE or disc boot entry.
- [ ] 3.4 Implement client-loss and detach behavior: a dropped connection halts before the next instruction, an explicit detach resumes a normal run, and a second connection is refused. Verify each case with a real LLDB session and a raw socket disconnect.

## 4. Shared state and device summaries

- [ ] 4.1 Add a `qRcmd` `fields` command over the shared `DebugState` schema with path, depth, category, and array-limit filters; render output through `O` packets and `OK`. Verify `monitor fields gpu.status`, `monitor fields spu.voice[3]`, and a `guest`-category query return paths, offsets, and values, and that state-block writes are rejected.
- [ ] 4.2 Add monitor summaries for machine, bus, cache, CPU, GPU, timers, DMA, interrupts, SPU, CD-ROM, MDEC, SIO0/pad, memory card, disc, and GTE using the shared decoders. Verify each summary reports decoded fields, matches the agent/state-layer values, and does not perturb the device.
- [ ] 4.3 Add monitor command documentation to `docs/debugging.md`, including the state map, field paths, side-effect-free guarantee, and the `ps1_docs` references for each summary. Verify every documented command runs as written from an LLDB session.

## 5. Documentation and integration

- [ ] 5.1 Write `docs/debugging.md` with the LLDB attach recipe, the local Windows LLDB/Python DLL note, pseudo-region addresses, register sets, monitor commands, and the known limitation that this LLDB build has no MIPS disassembler. Verify each command block by running it.
- [ ] 5.2 Run an end-to-end manual session with a PS-EXE or CPU test ROM: attach, read registers, read RAM/BIOS/VRAM, set a breakpoint, continue, step, inspect `monitor fields` and all-subsystem summaries, detach, and confirm the game resumes. Record the exact commands and observed output in the change notes.
- [ ] 5.3 Build and test with `cmake --build --preset x64-windows-rel --target psx2 psx2_test` and `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`; also run the CPU and PeterLemon suites used by the project. Verify all pass.
- [ ] 5.4 Confirm the debug server is absent from normal runs: `psx2 --help` documents the flags, a run without them opens no socket, and a run with them reports the listening address. Verify with a port check and the help output.

## Workflow follow-up

- Implement `add-debug-state-inspection` before the field/state group; the RSP spike, registers, guest memory, and breakpoints can proceed without it.
- Consume the `DebugState` region map, field schema, and decoders instead of reading device fields in the RSP front-end.
- Commit each task group as soon as it builds and its tests pass, per the repository git rules.
- Archive the change after review and verify the archived `platform/debug-server` spec reflects the implemented behavior.
