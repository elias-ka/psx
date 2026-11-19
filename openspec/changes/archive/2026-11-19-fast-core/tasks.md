# Tasks

## 1. Build configuration

- [x] 1.1 Set the Release flags explicitly in `CMakePresets.json` (`/O2 /Ob2 /DNDEBUG`, plus `/GL` and `/LTCG` for link-time optimization) instead of inheriting them from the CMake cache. Verify: `cmake --preset x64-windows` then inspect `out/build/x64-windows/compile_commands.json` for `/O2`, `/Ob2`, and `/DNDEBUG` on every `src/v2` translation unit, and confirm `CMAKE_CXX_FLAGS_RELEASE` is non-empty in `CMakeCache.txt`.
- [x] 1.2 Confirm the preset repairs a tree whose cache lost its flags: copy the stale `CMakeCache.txt` aside, reconfigure with the preset, and verify the flags are restored without deleting the build directory. Record the recovery step in the preset comment.
- [x] 1.3 Build every target with link-time optimization enabled (`psx2 psx2_test psx2_test_cpu psx2_test_peterlemon psx2_test_gpu psx2_test_spu`) and run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`. If LTO surfaces a link or undefined-behaviour failure, drop `/GL` and `/LTCG`, keep `/O2`, and record the reason in `design.md`.
- [x] 1.4 Add throughput reporting to `psx2_test_spu`: record wall time per test and print emulated seconds, wall seconds, and the ratio in the summary. Verify: running the audio manifest prints the ratio, and the budget-differential method reproduces a rate near 15 M instructions/s for the optimized baseline.

## 2. Batched device advance

- [x] 2.1 Add `MACHINE_DEVICE_BATCH_CYCLES` (32) and a `device_cycles` counter to `Machine`, and restructure `machine_step` so devices advance once per batch with the accumulated cycles while `dma_run_pending` stays per instruction. Document the accuracy trade-off and the DMA asymmetry next to the constant. Verify: `cmake --build --preset x64-windows-rel --target psx2 psx2_test_cpu psx2_test_peterlemon psx2_test_gpu psx2_test_spu` then the full `ctest -R psx2` suite passes, with `psx2_spu_registers` and `psx2_amidog_cpu` called out specifically.
- [x] 2.2 Verify no cycle drift: the SPU audio captures must contain exactly the same frame counts as before (`PlayADPCMSample`, `PlaySong`, `Stereo`), and the GPU field-cadence tests must still pass. Verify: run the audio manifest and compare frame counts against the pre-change numbers recorded in 1.4.
- [x] 2.3 Measure throughput after batching with the budget-differential method and record the number in the change summary. Verify: the reported rate is higher than the 1.4 baseline.

## 3. CPU dispatch

- [x] 3.1 Replace the `PRIMARY[64]` function-pointer dispatch with a `switch` over `inst >> 26` and a nested `switch` for SPECIAL, keeping the handlers as `static inline` functions. Preserve pending-load publication, `written_mask` cancellation, and exception ordering exactly. Verify: `psx2_peterlemon_cpu`, `psx2_amidog_cpu`, and `psx2_jaczekanski_cpu` all pass.
- [x] 3.2 Trim per-instruction bookkeeping that the switch makes redundant (for example, only computing the pending-load cancellation mask when a load is actually pending). Verify: the same three CPU suites pass and `psx2_peterlemon_cpu` runs in less wall time than in 2.3.

## 4. Display conversion

- [x] 4.1 Convert the display a row at a time with the display-enabled, colour-depth, row-base, and wrap decisions hoisted out of the pixel path, keeping `gpu_display_pixel` as a wrapper over the same conversion. Verify: `psx2_gpu` passes with no image mismatches, and the windowed frontend still renders a correct frame.

## 5. Host audio

- [x] 5.1 Replace `SDL_ClearAudioStream` in `frontend_audio_push` with a read-and-discard of the oldest frames down to a one-field target, and raise the startup prefill to four staging blocks. Verify: a windowed run of `PlaySong` plays for two minutes without a discontinuity, and the captured audio in `psx2_spu_audio` is unchanged.
- [x] 5.2 Confirm the queue bound holds: with the emulator running faster than real time, the queued frame count returns to the bound instead of growing. Verify by observing the queue size over a windowed run (temporary diagnostic removed afterwards).

## 6. Acceptance

- [x] 6.1 Measure the three acceptance numbers with `psx2_test_spu`: at least 34 million emulated cycles per second, `PlaySong` (5.0 s emulated) in 6.5 s or less, and no change in captured frames or samples. Record them in the change summary.
- [x] 6.2 Run the complete suite on the Release build one final time and confirm `psx2_base`, `psx2_test_cpu`, `psx2_peterlemon_cpu`, `psx2_gpu`, `psx2_spu_registers`, and `psx2_spu_audio` all pass. Verify: `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`.

## Workflow follow-up

- Archive the change after review, confirming `platform/build-config`, `platform/host-audio`, and the `emulator/machine` delta are reflected in the main specs.
