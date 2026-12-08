# Tasks

## 1. Profile DMA loop share

- [ ] 1.1 Run `psx_bench --path game --profile` on a DMA-heavy workload and record the DMA section share; verify the profile prints dma/services lines
- [ ] 1.2 Gate check: if DMA word loops are negligible in profile, stop, record numbers in `design.md`, and do not land template duplication; decide CD-ROM loop inclusion from its budget-vs-direction cost split

## 2. Direction-specialized loops

- [ ] 2.1 Templatize `dma_run_gpu_block` and `dma_run_mdec` on `<bool ToDevice>` and `dma_run_spu` on `<bool ToDevice, bool ModeOk>` in `src/emulator/dma.cpp`, dispatching once from `dma_run_pending`; verify the `psx` target builds
- [ ] 2.2 Hoist the per-word RAM-window check behind a whole-transfer contiguity pre-check where provably in-window; verify `ctest --test-dir out/build/x64-windows -R psx --output-on-failure` passes

## 3. Verification and evidence

- [ ] 3.1 Run the GPU/DMA test ROMs via `ctest -R psx` and `psx_test_gpu --manifest roms/tests/gpu_tests.txt`; verify all pass
- [ ] 3.2 Run at least five alternating paired transfer/game bench sessions; verify transfer cases improve >=1.10x median where measurable and game `--profile` DMA share does not regress (no frame-rate claim)
- [ ] 3.3 Run three clean Release builds of the `psx` target before/after; verify post-change median within 1.10x of baseline per `BENCHMARK.md`
- [ ] 3.4 Record profile shares, paired medians, and outcome in `design.md`; run clang-format on changed files and verify no violations

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived result.
