# Tasks

## 1. GPU timing state and reset defaults

- [x] 1.1 Add the scanline, field, line-accumulator, VBlank, and field-ready fields to `Gpu`; define the NTSC half-cycle line constant and cite `ps1_docs/gpu/timings.md` and `ps1_docs/gpu/status-register.md`. Verify `cmake --build --preset x64-windows-rel --target psx2_base` succeeds.
- [x] 1.2 Update `gpu_clear_state` with the documented display defaults (`Y1=0x10`, `Y2=0x100`, 256x240 NTSC, display off) and a restarted field clock. Verify `psx2` builds and `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` passes.
- [x] 1.3 Run `psx2_test_gpu --manifest roms/tests/gpu_tests.txt` and confirm all golden-image tests still pass after the reset-state changes.

## 2. Scanline and field clock

- [x] 2.1 Implement `gpu_step` with the half-cycle accumulator, scanline advance, 263-line 240p fields, and 263/262-line 480i field alternation; cite the timing and status pages. Verify `psx2` builds.
- [x] 2.2 Implement VBlank range detection from `Y1`/`Y2`, the `field_ready` flag at VBlank start, display-off operation, and suppression when `Y2` is outside the field. Verify `psx2` builds.
- [x] 2.3 Wire `gpu_step(&machine->gpu, 1)` into `machine_step` after the CPU/DMA work, initially without raising IRQ0. Run the headless BIOS and sample `gpu.scanline`/`gpu.field_lines` over several seconds; confirm the scanline advances and wraps at 263 lines in the BIOS's 240p mode.
- [x] 2.4 Replace the one-cycle GPU tick with `MACHINE_CPU_CYCLES_PER_STEP = 3` and pass it to `gpu_step`. Verify `psx2` builds and the headless BIOS VBlank counter advances without the repeated `VSync: timeout` state.

## 3. VBlank IRQ0

- [x] 3.1 Add `INTERRUPTS_IRQ_VBLANK = 0` to `interrupts.h` and raise that source from `machine_step` when `gpu_step` reports a VBlank start. Verify `psx2` builds and the existing `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` suite passes.
- [x] 3.2 Verify the BIOS VBlank path: after 20 seconds the VBlank counter reached 1077 and advanced at roughly 60 Hz, `I_STAT` returned to zero, and no `VSync: timeout` lines followed `ResetCallback: _96_remove ..`. The shell is now in the GPU status wait at `0x800509AC`..`0x800509BC`.

## 4. GPUSTAT field bits

- [x] 4.1 Implement GPUSTAT bit 31/13 updates for 240p and the simplified 480i field values, using a mask that preserves draw-state, DMA, display-enable, and GPU IRQ bits; cite `ps1_docs/gpu/status-register.md`. Verify `psx2` builds.
- [x] 4.2 Verify the field bits through the headless BIOS: 3245 stable samples matched bit 31 = scanline parity during 240p display, zero in VBlank, and bit 13 = one. The low status bits stayed constant at `0x1480060A` with bits 31/13 removed, and `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` passed.

## 5. Frontend frame boundary

- [x] 5.1 Remove `MACHINE_CPU_CYCLES_PER_FRAME`, update `machine_run_frame` to run until the GPU reports the next field boundary, and change the SDL loop in `main.cpp` to step until `gpu.field_ready` before presenting. Verify `psx2` builds.
- [x] 5.2 Run `psx2 --headless roms/SCPH1001.BIN` for a few seconds to confirm the headless path is unchanged, and run the windowed frontend long enough to confirm the window presents and exits cleanly. The headless path booted normally; the windowed frontend ran for 5 seconds without errors and was terminated manually after the check.

## 6. Integration verification

- [x] 6.1 Run the full v2 build and test set: `cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_cpu psx2_test_peterlemon psx2_test_gpu`, then `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`. Confirm all pass.
- [x] 6.2 After 30 seconds the VBlank counter reached 1714 with `I_STAT=0`, `I_MASK=9`, and no VSync timeout lines after `ResetCallback`. GPUSTAT read `0x1480260A` (bit 27 RFFL zero), and the hot PC was `0x800509AC`..`0x800509BC`. The next hardware wait is GP0 VRAM readback (`0xC0`) / GPUREAD / RFFL, which is a follow-up change.
- [x] 6.3 Updated `design.md` for the 3-cycle-per-instruction estimate, the prerequisite SWR decode fix, and the observed GP0 RFFL next dependency. The remaining design deviations are recorded in the change's goals and open questions.

## 7. Prerequisite CPU decode fix

- [x] 7.1 Move `op_swr` from primary opcode `0x2C` to the correct MIPS `SWR` slot `0x2E` and leave `0x2C` empty. Verify `psx2` builds, `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` passes, and the headless BIOS no longer raises the Reserved Instruction exception at `0x8004443C`.

## Workflow follow-up

- Archive the change after the BIOS-progress checkpoint is reviewed and the project's review requirements are satisfied.
