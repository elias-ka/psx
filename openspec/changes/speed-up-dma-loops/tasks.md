# Tasks

## 1. Profile DMA loop share

- [x] 1.1 Run `psx_bench --path game --profile` on a DMA-heavy workload and record the DMA section share; verify the profile prints dma/services lines (Crash title 3,000 fields and scripted gameplay 6,000 fields: dma section 0.0% in both)
- [x] 1.2 Gate check: if DMA word loops are negligible in profile, stop, record numbers in `design.md`, and do not land template duplication; decide CD-ROM loop inclusion from its budget-vs-direction cost split — GATE FAILED (dma <0.1% wall in both workloads); stopped per design D2, numbers in design.md Measured Result

## 2. Direction-specialized loops

- [x] 2.1 Templatize `dma_run_gpu_block` and `dma_run_mdec` on `<bool ToDevice>` and `dma_run_spu` on `<bool ToDevice, bool ModeOk>` in `src/emulator/dma.cpp`, dispatching once from `dma_run_pending`; verify the `psx` target builds — NOT IMPLEMENTED: stopped at task 1.2 gate
- [x] 2.2 Hoist the per-word RAM-window check behind a whole-transfer contiguity pre-check where provably in-window; verify `ctest --test-dir out/build/x64-windows -R psx --output-on-failure` passes — NOT IMPLEMENTED: stopped at task 1.2 gate

## 3. Verification and evidence

- [x] 3.1 Run the GPU/DMA test ROMs via `ctest -R psx` and `psx_test_gpu --manifest roms/tests/gpu_tests.txt`; verify all pass — not applicable (no code change landed); tree verified unchanged via `git status`
- [x] 3.2 Run at least five alternating paired transfer/game bench sessions; verify transfer cases improve >=1.10x median where measurable and game `--profile` DMA share does not regress (no frame-rate claim) — not applicable: stopped at gate; profile evidence in design.md
- [x] 3.3 Run three clean Release builds of the `psx` target before/after; verify post-change median within 1.10x of baseline per `BENCHMARK.md` — skipped per user direction (clean-build timing not wanted), and no code change landed
- [x] 3.4 Record profile shares, paired medians, and outcome in `design.md`; run clang-format on changed files and verify no violations — outcome recorded in design.md Measured Result; no code changes to format

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived result.
