# Tasks

## 1. Reference sequence

- [x] 1.1 Document the expected boot order and target color from the hardware reference and, if available, a capture from another emulator: the wordmark is dark blue, and the blue ramp is current when it is drawn. Verify the note records the source, the expected frame/timing, and the target palette values.

## 2. Trace the ordering

- [x] 2.1 Add temporary read-only instrumentation that records timestamps for palette ramp uploads (destination and values), the wordmark draw (`GP0 0x2C` with CLUT `0x780C`), VBlank/IRQ0, timer and CD activity, and the shell PC. Verify the trace shows the blue ramp, the gold ramp, and the wordmark draw in order.
- [x] 2.2 Correlate the trace to identify which event immediately precedes the gold ramp and whether the wordmark draw is late relative to the blue ramp. Verify the correlation is reproducible over at least three runs.

## 3. Classify and decide

- [x] 3.1 Classify the cause as phase/ordering or palette placement and record the evidence in `design.md`. Verify the decision names the specific event or address and explicitly rules out the other branch.
- [x] 3.2 Select the minimal high-level fix direction and record it in `design.md`, or apply the stop rule if it needs BIOS kernel/CD internals. Verify the decision names the files/subsystems a follow-up change would touch and is consistent with the high-level emulation scope.

## 4. Close out

- [x] 4.1 Remove all temporary diagnostics and verify `git diff -- src/v2` adds no logging. Verify `psx2 --headless roms/SCPH1001.BIN` still runs and `ctest --test-dir out/build/x64-windows -R psx2` passes, along with the GPU and PeterLemon manifests (4/4, 18/18, 29/29).

## Workflow follow-up

- If the fix needs code or spec changes, propose a separate change (or update this proposal's scope) rather than implementing it here.
- Sync any delta if `skip_specs` changes, then archive this change.
