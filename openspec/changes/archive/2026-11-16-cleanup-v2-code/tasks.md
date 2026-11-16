# Tasks

## 1. Remove the dead machine frame layer

- [x] 1.1 Delete `Machine::frame_scratch`, the `frame_scratch` parameter of
  `machine_create()`, `machine_frame_begin()`, and `machine_run_frame()`;
  update the four call sites in `main.cpp`, `cpu_test_runner.cpp`,
  `gpu_test_runner.cpp`, and `peterlemon_runner.cpp`. Verify
  `rg "frame_scratch|machine_frame_begin|machine_run_frame" src/v2` returns
  nothing and the `psx2`, `psx2_test_cpu`, `psx2_test_peterlemon`, and
  `psx2_test_gpu` targets build.
- [x] 1.2 Give each runner a single scratch-arena owner and confirm image
  buffers outlive the run loop in `gpu_test_runner.cpp`. Verify
  `psx2_test_gpu --manifest roms/tests/gpu_tests.txt` still reports the same
  pass/fail summary.

## 2. Decode CPU operands once

- [x] 2.1 Add `InstFields` and a single decode point in `execute()`; convert
  the `SPECIAL` table and its handlers. Verify
  `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`
  passes before converting the other tables.
- [x] 2.2 Convert `REGIMM` and the `PRIMARY` immediate and branch handlers,
  preserving signed-immediate uses (`op_addi`, `op_slti`, branches). Verify
  the PeterLemon manifest passes.
- [x] 2.3 Convert load/store handlers and fold the repeated LWL/LWR/SWL/SWR
  align-mask-shift logic into shared helpers. Verify the full PeterLemon
  manifest passes and `ctest --test-dir out/build/x64-windows -R psx2
  --output-on-failure` is clean.

## 3. Split GPU and rasterizer functions

- [x] 3.1 Split `gp1_write()` into `gp1_read_info()` and command handling.
  Verify the GPU manifest passes and `psx2` builds.
- [x] 3.2 Remove `Gpu::upper_vram`, `gpu_soft_reset()`,
  `TextureInfo::aliased`, `sample_texel_ordered()`, and
  `texture_overlaps_dest()`. Verify the GPU manifest passes with identical
  output.
- [x] 3.3 Split `draw_triangle()` into vertex ordering plus span emission and
  replace the long `write_span_*` argument lists with `SpanParams`. Verify
  the GPU manifest passes, especially textured, Gouraud, semi-transparent,
  and mask-bit cases.
- [x] 3.4 Remove the stale `openspec/changes/bus-fastmem` comment in `bus.h`
  and point at the archived path or drop it. Verify `psx2` builds.

## 4. Split runner entry points and remove `std::vector`

- [x] 4.1 Extract `run_entry()` from `gpu_test_runner.cpp:main`, keeping
  manifest parsing, image decode/compare, and reporting separate. Verify the
  GPU manifest produces the same summary.
- [x] 4.2 Extract per-test helpers from `cpu_test_runner.cpp` and
  `peterlemon_runner.cpp`; replace `std::vector`/`std::string` with fixed
  `PeterEntry`/`Str` arrays and arena storage. Verify
  `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt` and
  `psx2_test_cpu --help` behave as before.
- [x] 4.3 Extract `load_bios()` and `load_exe()` from `main.cpp:main`. Verify
  `psx2 --help` and a headless PS-EXE smoke run.
- [x] 4.4 Extract timer-interrupt raising and GPU IRQ latching from
  `machine_step()`. Verify the PeterLemon manifest still passes.

## 5. Includes, interfaces, and shared helpers

- [x] 5.1 Remove `raster.h` from `gpu.h` and include it from `gpu.cpp`;
  forward-declare `Machine` in `test_harness.h`; add missing direct includes
  (`<cstdlib>` in `test_base.cpp`, `<cstring>` in `test_harness.cpp`). Verify
  all psx2 targets build.
- [x] 5.2 Make `tty_putc()` and `dma_channel_enabled()` internal and delete
  `manifest_validate()`. Verify all psx2 targets build and `psx2_test`
  passes.
- [x] 5.3 Hoist `path_dir()` into `test_harness`, `width_mask()` into
  `base.h`, and 15-bit color packing/expansion into `color.h`; update
  `gpu.cpp`, `raster.cpp`, and `gpu_test_runner.cpp`. Verify the GPU manifest
  passes and `psx2_test` passes.

## 6. Integration verification

- [x] 6.1 Build `psx2 psx2_test psx2_test_cpu psx2_test_peterlemon
  psx2_test_gpu` and run `ctest --test-dir out/build/x64-windows -R psx2
  --output-on-failure`; verify every test passes.
- [x] 6.2 Run the PeterLemon and GPU manifests end to end and compare their
  summaries with the pre-change baseline; verify no new failures.
- [x] 6.3 Run `openspec validate cleanup-v2-code --strict` and verify it
  passes.

## Workflow follow-up

- Review and archive the change.
- After archive, edit `openspec/specs/emulator/machine/spec.md` to drop
  "frame-scratch" from the Purpose line; OpenSpec preserves established
  purposes, so the delta cannot carry this edit.
- Re-read the archived `emulator/machine` spec to confirm the removed
  requirement and updated purpose are consistent.
