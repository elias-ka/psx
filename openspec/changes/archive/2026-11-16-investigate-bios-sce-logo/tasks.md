# Tasks

## 1. Add the SCE intro trace

- [x] 1.1 Add temporary `PSX2_TRACE_INTRO`-gated tracing in `src/v2` for the field number, `display_start_x/y`, display H/V range, draw area/offset, `tpage`, and `GPUSTAT`. Verify the trace is emitted once per emulated field while `psx2 roms/SCPH1001.BIN` runs.
- [x] 1.2 Add tracing for GP0 `E1`..`E6` writes, CPU-to-VRAM uploads, and the `0x2C`/`0x2D`/`0x30`/`0x38` primitives (vertex/UV/CLUT words). Verify the SONY quad and at least one diamond primitive appear in the trace.
- [x] 1.3 Add tracing for the kernel frame counter (`0x80079D9C`), Timer1 count (`0x1F801110`), VBlank IRQ, and the shell state words (`0x80066940`, `0x80066948`). Verify the trace shows the state 50 to state 25 transition and the `VSync: timeout` field.
- [x] 1.4 Verify the trace writes to a bounded arena/static buffer with no general-purpose allocation and can be enabled/disabled without changing normal behavior. Run `cmake --build --preset x64-windows-rel --target psx2` and confirm the normal run is quiet without `PSX2_TRACE_INTRO`.

## 2. Capture the reference and baseline

- [x] 2.1 Capture a psxe reference run with the same `SCPH1001.BIN` during the SCE logo, including the full frame and the raw 1024x512 VRAM if its debug view is available. Verify the capture shows the gray background, blue SONY text, the full diamond, and `COMPUTER ENTERTAINMENT`.
- [x] 2.2 Capture three `psx2` baseline traces of the SCE logo. Verify the field/step ordering of the gray fill, wordmark draw, display swp, and shell state is reproducible across all three runs.

## 3. Trace and classify the three symptoms

- [x] 3.1 From the trace, determine whether the bottom 640x240 buffer at VRAM `y=240` is ever filled with the gray background. Verify the result names the field(s) and the fill command or records that no fill occurred.
- [x] 3.2 From the trace, determine the field where the blue palette is replaced by the gold palette relative to the field where the `0x2C` wordmark quad is drawn. Verify the result records both field numbers and the CLUT contents at `(192,480)`.
- [x] 3.3 From the trace, determine whether the lower diamond triangles are submitted but clipped by the draw area, or never submitted. Verify the result records the diamond primitive words, the draw area/offset, and the visible clip boundary.
- [x] 3.4 From the trace, determine whether the shell state 25 transition precedes or follows the last SCE draw, and whether it depends on a device response. Verify the result names the state and the last relevant GPU command.
- [x] 3.5 Record the classification for each symptom (timing, buffer/presentation, splash phase, or boot gating) in `design.md`. Verify each classification cites the trace evidence and rules out the other branches from the design's decision gates.

## 4. Test the timing hypothesis

- [x] 4.1 Measure the CPU instruction count between consecutive VBlank edges and the Timer1 delta returned by the kernel VSync routine. Verify the measurement shows whether the current 3-cycles-per-instruction ratio is the source of the `VSync: timeout`.
- [x] 4.2 Run a temporary 1-cycle-per-instruction experiment without changing the GPU timing model. Verify whether the wordmark draw moves ahead of the gold palette write while the GPU and PeterLemon manifests still run.
- [x] 4.3 Confirm whether the SCE splash executes the GTE (sample the GTE range and the libgpu range during the splash). Verify the result records the hot PC ranges and whether `RTPS`/`RTPT` are executed.

## 5. Select the fix direction

- [x] 5.1 For each confirmed cause, select the minimal v2 fix and name the files/subsystems it touches. Verify the direction is consistent with the high-level emulation scope and does not special-case the intro.
- [x] 5.2 Apply the stop rule if the remaining gap requires BIOS kernel, scheduler, or CD/mechacon internals. Verify the limitation and the trade-off are recorded in `design.md`.
- [x] 5.3 Update `design.md` Findings with the trace results and the selected fix direction, including the ps1_docs pages used for the decision. Verify the findings distinguish observed behavior from inferred causes.

## 6. Close out

- [x] 6.1 Remove all temporary `PSX2_TRACE_INTRO` diagnostics and verify `git diff -- src/v2` contains no tracing. Run `cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_cpu psx2_test_peterlemon` and confirm the build succeeds.
- [x] 6.2 Run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` and the PeterLemon manifest `./out/build/x64-windows/src/v2/psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`. Verify all tests pass.
- [x] 6.3 Run the GPU manifest `./out/build/x64-windows/src/v2/psx2_test_gpu --manifest roms/tests/gpu_tests.txt`. Verify all GPU tests pass.
- [x] 6.4 Record the final investigation result and the follow-up scope in `design.md`, then verify the change is ready to archive.

## Workflow follow-up

- Propose the implementation fix as a separate change rather than implementing it here.
- Archive this change after the investigation result is recorded.
