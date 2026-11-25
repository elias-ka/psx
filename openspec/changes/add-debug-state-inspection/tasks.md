# Tasks

## 1. Schema generator and debug state foundation

- [x] 1.1 Add `tools/gen_debug_state.py` with a shim translation unit and Clang AST JSON parsing for project structs. Verify it emits descriptors for a small record (`Interrupts`) and that `--check` detects a changed generated file.
- [x] 1.2 Generate `src/v2/debug_state_schema.inc` for all exposed structs, including nested records, arrays, `offsetof` expressions, array counts, categories, and pointer exclusion reasons. Verify the generated file compiles in `psx2_base` and `psx2_test` builds.
- [x] 1.3 Add the arena-allocated `DebugState` object and the struct/field descriptor types. Verify `psx2_test` covers descriptor lookup, field-path parsing (`gpu.status`, `spu.voice[3].pitch_reg`), and invalid paths.

## 2. Region map and sanitized mirrors

- [x] 2.1 Define the subsystem region table with the `0xE0000000` state blocks and the `0xF...` large buffers, plus compile-time size/overlap checks. Verify a table test enumerates every subsystem, every region is non-overlapping, and each struct fits its 64 KiB block.
- [x] 2.2 Implement the zeroed sanitized mirror for machine, bus, cache, and CPU state, copying non-pointer fields and leaving pointers and child views zero. Verify CPU registers, internal delay/load fields, bus mirror settings, cache settings, and machine counters match the live structs; verify pointer and padding bytes read zero.
- [x] 2.3 Extend the mirror to GPU, timers, DMA, interrupts, SPU, CD-ROM, MDEC, SIO0/pad/memory card, disc, and GTE. Verify at least one scalar, one array element, and one nested field per subsystem against the live struct.
- [x] 2.4 Add the large buffer regions for VRAM (1 MiB), SPU RAM (512 KiB), both memory cards (128 KiB each), and MDEC input/output (256 KiB/1 MiB). Verify exact sizes, non-overlap, and that reads match `Gpu.vram`, `Spu.ram`, the card data arrays, and the MDEC buffers.
- [x] 2.5 Implement dirty tracking and on-demand mirror rebuilds after a step or continue. Verify a read while halted sees the new values, repeated reads with no execution are identical, and no state work occurs when no debug front-end is active.

## 3. Field queries, decoders, and snapshots

- [ ] 3.1 Implement the field query API with depth, path, category, and array-limit filters. Verify `fields gpu --depth 1`, `fields spu.voice[3]`, `fields timers.channel[0].mode`, and the limit behavior.
- [ ] 3.2 Add the category annotations and exclusion manifest: `guest`, `emulator`, `host`, and `excluded` with a reason. Verify `--category guest` omits scheduler/code-cache internals and that every pointer/handle has an exclusion reason.
- [ ] 3.3 Add pure decoders for GPUSTAT, timer mode, DMA CHCR/DPCR/DICR, SPU control/status/ADSR, CD-ROM status/cause/mode, SIO0 STAT/CTRL, pad buttons, and memory-card flags. Verify each decoder returns the raw value plus named bits, and a test covers the documented bit masks.
- [ ] 3.4 Implement snapshot capture and diff over the schema order, with schema/build tags and a bounded snapshot store. Verify a full SPU snapshot contains every voice field, a step diff reports changed PC/cycle/device fields, and mismatched tags are rejected.
- [ ] 3.5 Verify state queries are passive: read a subsystem with active CD/SPU FIFO counts twice, compare every field, and confirm no FIFO position, flag, or timer changed.

## 4. Completeness, documentation, and integration

- [ ] 4.1 Wire the generator `--check` into the developer checks and add a completeness test that fails when a struct field is added without regeneration or a pointer is missing from the exclusion manifest. Verify both failure modes intentionally.
- [ ] 4.2 Write `docs/debug-state.md` with the region map, field-path syntax, categories, snapshot/diff workflow, pointer exclusion policy, and the generated-schema regeneration command. Verify every documented path and address against a test harness.
- [ ] 4.3 Add a short integration harness that reads one field per subsystem through the public state API and compares it with the live struct. Verify it passes for a freshly created machine and after a stepped machine.
- [ ] 4.4 Build and test with `cmake --build --preset x64-windows-rel --target psx2 psx2_test` and `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`. Verify all pass and that a normal run without a debug client is unchanged.

## Workflow follow-up

- Implement this state layer before or alongside the LLDB RSP spike; the two front-end changes consume it for field/state views.
- Update `add-lldb-debug-server` and `add-agent-debug-interface` to use the `DebugState` APIs instead of their local device-field reads.
- Regenerate `debug_state_schema.inc` whenever a device struct changes; treat the `--check` failure as a build break.
- Commit each task group as soon as it builds and its tests pass, per the repository git rules.
- Archive the change after review and verify the archived `platform/debug-state` spec reflects the implemented region map and schema behavior.
