# Tasks

## 1. Capture the phase settings

- [x] 1.1 Trace Timer1 `MODE`/`COMP`, the wait target, and the shell PC at the ~7.4 s palette recolor and the ~9.3 s wordmark draw. Verify the trace shows the register values and the wait transition at both points.

## 2. Trace the trigger

- [x] 2.1 Add temporary `PSX2_TRACE_INTRO` instrumentation for palette uploads (destination and values), the wordmark draw, VBlank, Timer1 register accesses, CD/kernel I/O, and the shell PC. Verify the trace captures both transitions.
- [x] 2.2 Run the trace three times and correlate the event immediately preceding the gold recolor and the wordmark draw. Verify the ordering is reproducible by emulated step count across all three runs.

## 3. Classify and decide

- [x] 3.1 Classify the recolor as an intentional animation phase or a missing trigger and record the evidence in `design.md`. Verify the classification names the specific event or register and rules out the other branch.
- [x] 3.2 Select the minimal high-level fix direction and record it in `design.md`, or apply the stop rule if the trigger needs BIOS kernel/CD internals. Verify the decision names the files/subsystems a follow-up change would touch and is consistent with the high-level emulation scope.

## 4. Close out

- [x] 4.1 Remove all temporary diagnostics and verify `git diff -- src/v2` adds no logging. Verify `psx2 --headless roms/SCPH1001.BIN` still runs and `ctest --test-dir out/build/x64-windows -R psx2` passes, along with the GPU and PeterLemon manifests (4/4, 18/18, 29/29).

## Workflow follow-up

- If the classification calls for a fix, propose it as a separate change rather than implementing it here.
- Archive this change after the investigation result is recorded.
