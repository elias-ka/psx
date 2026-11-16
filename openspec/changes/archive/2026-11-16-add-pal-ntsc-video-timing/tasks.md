# Tasks

## 1. PAL test asset

- [x] 1.1 Obtain a PAL PS-EXE (use a local PAL game or build a minimal psn00bsdk probe that selects PAL mode, sets `Y1=0x13`/`Y2=0x133`, polls VSync and Timer1, and draws PASS/FAIL); verify `psx2 --exe <path>` loads and starts it, accepting that the probe may wait at VSync until the timing fix lands.

## 2. Mode-aware GPU line clock

- [x] 2.1 Add PAL line and field constants plus a `gpu_line_half_cycles` helper in `src/v2/gpu.h` and `src/v2/gpu.cpp`, citing `ps1_docs/gpu/timings.md`; verify `cmake --build --preset x64-windows-rel --target psx2 psx2_test_gpu` succeeds.
- [x] 2.2 Make `gpu_step` subtract the active mode's line period so `GP1(08)` NPB selects 4305 or 4335 half-cycles; verify `ctest --test-dir out/build/x64-windows -R psx2_gpu --output-on-failure` still passes with NTSC timing unchanged.

## 3. PAL field length and VBlank

- [x] 3.1 Make `gpu_field_lines_for` return 314 lines non-interlaced and 313/312 interlaced in PAL mode while keeping 263/262 in NTSC, and keep `GP1(00)` restoring 263-line NTSC timing; verify `cmake --build --preset x64-windows-rel --target psx2_test_gpu psx2_test_peterlemon` and `ctest --test-dir out/build/x64-windows -R "psx2_gpu|psx2_peterlemon_cpu" --output-on-failure` pass.
- [x] 3.2 Run the PAL probe from 1.1 and verify lines `0x133`-`313` and `0`-`0x12` report VBlank and IRQ0 is raised at line `0x133`; record the trace or probe output.

## 4. Field duration for pacing

- [x] 4.1 Add `field_half_cycles` and `last_field_half_cycles` to `Gpu`, accumulate the active line period on each scanline, and snapshot it on the field wrap; verify `cmake --build --preset x64-windows-rel --target psx2` succeeds.
- [x] 4.2 Add `gpu_field_duration_ns` and confirm in a temporary debug print that 263 lines at 4305 half-cycles yields about 16.7 ms and 314 lines at 4335 half-cycles yields about 20.1 ms; remove the print after checking.

## 5. Emulated-rate presentation

- [x] 5.1 Add a frontend pace step that anchors the deadline before `frontend_present`, sleeps to `gpu_field_duration_ns`, and skips the delay when presentation overran; call it only from the interactive loop in `src/v2/main.cpp`; verify `cmake --build --preset x64-windows-rel --target psx2` succeeds.
- [x] 5.2 Run an NTSC EXE with a temporary frame counter and confirm about 59.8 frames per second, then run the PAL probe from 1.1 and confirm about 49.8 frames per second; verify the window remains responsive when minimized.

## 6. Integration and acceptance

- [x] 6.1 Build `psx2 psx2_test psx2_test_cpu psx2_test_peterlemon psx2_test_gpu` and run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`; verify all existing NTSC suites pass.
- [x] 6.2 Boot the SCPH1001 BIOS with `psx2` and verify the intro still presents and runs at the NTSC rate with no regression.
- [x] 6.3 Run the PAL probe from 1.1 end to end and verify the program progresses past VSync, reports about 314 Timer1 ticks per field, and presents at about 50 Hz.
- [x] 6.4 Run `openspec validate add-pal-ntsc-video-timing --strict` and verify the change validates; confirm the GPU spec delta matches the implemented timing.

## Workflow follow-up

- Archive the change after PAL acceptance is recorded and the project review requirements are satisfied.
