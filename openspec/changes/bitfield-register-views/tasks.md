# Tasks

## 1. GPU stored registers

- [x] 1.1 Add GPUSTAT stored-bit fields, shared `TpageBits`/`TexWindowBits`union types used by `Gpu` and `RasterState`, and the display-mode view; audit whole-struct assignments of `Gpu`/`RasterState` first and convert sites to `.value` copies; verify layouts against `ps1_docs/gpu/status-register.md`, `rendering-attributes.md`, and `display-control-commands-gp1.md` in the same commit. Verify `cmake --build --preset x64-windows-rel --target psx_cli psx` succeeds, `ctest --test-dir out/build/x64-windows -R psx_gpu --output-on-failure` passes, and `./out/build/x64-windows/bin/psx_test.exe` exits 0

## 2. GPU packet decode views

- [x] 2.1 Add temporary views for GP0 command words, GP1 parameter unpacking, `RasterPrim` CLUT coordinates, and signed vertex halves at their existing decode sites in gpu.cpp/raster.cpp (no stored-state shape changes); verify `cmake --build --preset x64-windows-rel --target psx_cli psx` succeeds and `ctest --test-dir out/build/x64-windows -R psx_gpu --output-on-failure` passes
- [x] 2.2 Bench spot-check the GPU decode paths before/after (`psx_bench --path all`, plus `--path raster` when available, same scenario); verify no regression beyond run-to-run noise and record the numbers in the commit message

## 3. DMA CHCR

- [x] 3.1 Add the CHCR view (direction, step, sync mode, start, force) to `DmaChannel`, keeping the raw word for OTC masked writes; verify `cmake --build --preset x64-windows-rel --target psx_cli psx` succeeds and `./out/build/x64-windows/bin/psx_test.exe` (DMA cases) exits 0

## 4. SPU control and ADSR

- [x] 4.1 Add the SPUCNT control view and per-voice ADSR1/ADSR2 segment views, transcribed from the existing decode sites and cross-checked with `ps1_docs/spu/soundprocessingunitspu.md`; verify `cmake --build --preset x64-windows-rel --target psx_cli psx` succeeds and `ctest --test-dir out/build/x64-windows -R psx_spu --output-on-failure` passes

## 5. GTE command, flag, and color

- [x] 5.1 Add the command-word view at GTE decode, named fields for individually-set flag bits (index-parameterized sets stay raw), and convert `GteColor` to named r/g/b/code views if the indexed-access audit supports it (otherwise record why it was dropped in the commit message); verify `cmake --build --preset x64-windows-rel --target psx_cli psx` succeeds, `./out/build/x64-windows/bin/psx_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt` passes, and `./out/build/x64-windows/bin/psx_test.exe` exits 0
- [x] 5.2 Bench spot-check the COP2 decode path before/after (`psx_bench --path all`, same scenario); verify no regression beyond run-to-run noise and record the numbers in the commit message

## 6. CD-ROM mode/status and sector headers

- [x] 6.1 Add mode-byte and status-byte views replacing mask composition on the stored bytes, and temporary views for XA header and subheader fields at their decode sites; transcribe mode-byte bit meanings from `ps1_docs/cdr/cdromdrive.md`; verify `cmake --build --preset x64-windows-rel --target psx_cli psx` succeeds and `./out/build/x64-windows/bin/psx_test.exe` (CD-ROM cases) exits 0

## 7. MDEC control and command

- [x] 7.1 Add control-bit views and a temporary command-word view at decode, verified against `ps1_docs/cpu/mdec/macroblockdecodermdec.md`; verify `cmake --build --preset x64-windows-rel --target psx_cli psx` succeeds and `./out/build/x64-windows/bin/psx_test.exe` (MDEC cases) exits 0

## 8. Timer mode

- [ ] 8.1 Add the timer mode view over the stored mode word (INTF readback stays composed from the toggle state); verify bit meanings against `ps1_docs/system/timers.md`; verify `cmake --build --preset x64-windows-rel --target psx_cli psx` succeeds and `./out/build/x64-windows/bin/psx_test.exe` exits 0

## 9. SIO0/SIO1 control

- [ ] 9.1 Add control-register views for SIO0 and SIO1 from the existing `SIO*_CTRL/CR_*` constants, verified against `ps1_docs/sio/serialinterfacessio.md`; status composition from state booleans is unchanged; verify `cmake --build --preset x64-windows-rel --target psx_cli psx` succeeds and `./out/build/x64-windows/bin/psx_test.exe` (SIO cases) exits 0

## 10. Integration verification

- [ ] 10.1 Full regression pass on the final tree; verify `ctest --test-dir out/build/x64-windows -R psx --output-on-failure` passes, `./out/build/x64-windows/bin/psx_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt` passes (29/29), and `./out/build/x64-windows/bin/psx_test.exe` exits 0

## Workflow follow-up

- Archive the change after review once implementation is complete and verified.
- The deferred areas (instruction-word view, COP0 views, rasterizer texel fields) remain candidates for a separate follow-up change.
