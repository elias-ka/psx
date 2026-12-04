# Tasks

## 1. Measurement baseline

- [x] 1.1 Add `GpuStats` counters for command words, data words, primitives, uploaded/filled/copied/read/display pixels, and expose them through `psx_bench --stats`; verify a benchmark run prints the counters.
- [x] 1.2 Add `psx_bench --path transfers` with a scratch `Gpu` and VRAM covering a 1 MB upload, a full-VRAM fill, a disjoint copy, a masked copy, and a full readback; verify it reports words/s and pixels/s for each case.
- [x] 1.3 Record the baseline numbers in the change notes or a task comment; verify the same command reproduces them within normal run-to-run noise.

## 2. Remove the in-VRAM bilinear filter

- [x] 2.1 Remove `RasterState.bilinear`, `SpanParams.bilinear`, `sample_texel_bilinear`, the `Bilinear` template parameter, and the bilinear dispatch from `src/emulator/raster.cpp` and `src/emulator/raster.h`; verify the software rasterizer's nearest output with `psx_test_gpu`.
- [x] 2.2 Remove `Gpu.filter_bilinear`, its preservation in `gpu_clear_state`, `Options.bilinear_filter`, the `[video] bilinear` load/save in `settings.cpp`, and the UI toggle in `ui.cpp`; verify `psx --help` and a clean build of `psx`, `psx_cli`, and `psx_test`.
- [x] 2.3 Confirm the `emulator/gpu` delta is applied by running `openspec validate optimize-gpu-host-path` and checking no in-VRAM filter requirement remains.
- [x] 2.4 Run `ctest --test-dir out/build/x64-windows -R psx --output-on-failure` and `./out/build/x64-windows/bin/psx_test_gpu --manifest roms/tests/gpu_tests.txt`; verify all GPU tests still pass.

## 3. Upload and readback cursors

- [x] 3.1 Replace the `copy_index % copy_w` / `/ copy_w` arithmetic in `copy_word` with `copy_cx`/`copy_cy` cursors; verify the 1 MB upload case in `psx_bench --path transfers` improves and `MemoryTransfer16BPP` still passes exactly.
- [x] 3.2 Retain the odd-width held-halfword behavior and verify `GP1(01)` flushes it; use the purpose-built JaCzekanski transfer cases if runnable, otherwise add a targeted PS-EXE manifest entry that exercises the row straddle.
- [x] 3.3 Replace `read_halfword`'s divide/modulo with read cursors and cache the transfer count; verify a full-VRAM readback in `psx_bench --path transfers` and the `MemoryTransfer` GPU tests.

## 4. Fill, copy, and readback writers

- [x] 4.1 Add row-segment fill with 32/64-bit stores and one DFE row decision per row; verify a full-VRAM fill in `psx_bench --path transfers` and the rectangle references.
- [x] 4.2 Add a disjoint, unmasked, untagged row-copy fast path and keep the ordered per-pixel loop for overlapping or masked copies; verify the `vram-to-vram-overlap` reference or the existing copy tests.
- [x] 4.3 Specialize transfer, fill, copy, and read loops on `pixel_tags == nullptr`; verify `--tag-dump` still writes correct tags for a traced field.

## 5. GPUSTAT, draw state, and timing cache

- [x] 5.1 Derive WFEP, IDLE, DREQ, and RFFL in `gpu_read` and remove `gpu_update_ready` from the per-word path; verify the JaCzekanski `gpustat` ROM or an equivalent GPUSTAT reference.
- [x] 5.2 Add the cached `RasterState` with dirty tracking on GP0(E1h)..GP0(E6h) and GP1(08h), refresh `dfe`/`interlace`/`field_bit` per access, and stop zero-initializing `RasterPrim`/`RasterState`; verify `psx_test_gpu` and the 480i references.
- [x] 5.3 Cache the line half-cycle period and add the `gpu_step` early-out; verify `psx_test_cpu` and compare `psx_bench --path precise` before and after.

## 6. DMA fast path

- [x] 6.1 Add `gpu_gp0_write` and route `dma_gpu_write_word` through it when both tracing hooks are off; keep the bus path when tracing is active; verify a GPU DMA upload in `psx_bench --path transfers` improves and traced runs still log words.
- [x] 6.2 Verify the GPU DMA block and linked-list paths with `psx_test_gpu` and the JaCzekanski DMA/GPU tests that are runnable.

## 7. Integration and documentation

- [x] 7.1 Run the full build: `cmake --build --preset x64-windows-rel --target psx_cli psx psx_test psx_test_cpu psx_test_peterlemon psx_test_gpu psx_bench`; verify it succeeds.
- [x] 7.2 Run `ctest --test-dir out/build/x64-windows -R psx --output-on-failure`; verify all configured tests pass.
- [x] 7.3 Run `./out/build/x64-windows/bin/psx_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt` and `./out/build/x64-windows/bin/psx_test_gpu --manifest roms/tests/gpu_tests.txt`; verify both suites pass.
- [x] 7.4 Re-run `psx_bench --path transfers`, `--path raster`, and `--path precise --profile`; verify the transfer numbers improved and nearest-sampled raster throughput is unchanged within noise.
- [x] 7.5 Run `openspec validate optimize-gpu-host-path --strict` and fix any spec-format findings.

## Workflow follow-up

- Archive the change after review and after the follow-up renderer change has a stable baseline.
