# Tasks

## 1. Baseline interpreter measurement

- [x] 1.1 Save the pre-change `psx_bench.exe` to `out/bench-baseline/` and record `--path nocache` and `--path all` rates; verify the saved binary reproduces the recorded baseline via `tools/bench_interpreter_pairs.py` sanity run

## 2. Direct BlockState memory classes

- [x] 2.1 Add `load_class<Width, Sign>` / `store_class<Width>` handlers operating on `BlockState` in `src/emulator/cpu.cpp`, committing immediately only for `BLOCK_LOAD_IMMEDIATE` ops, using predecoded `rs`/`aux` (no `InstFields` reconstruction); verify the `psx` target builds — implemented, measured, then REVERTED per design.md Measured Result (below 1.10x floor)
- [x] 2.2 Route cached-block load/store ops through the handlers, keeping delayed/cancel loads on the existing queue path and syncing to `Cpu` only at fault, `bus->immediate`, exception/delay-slot, and block-end boundaries; verify `psx_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt` passes — implemented (final direct-handler form, PeterLemon 29/29), then REVERTED per design.md

## 3. Verification and evidence

- [x] 3.1 Run `psx_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`; verify all CPU tests pass (29/29 on the final candidate; the first candidate failed LW/SW from an off-by-one BlockOp mask, caught here)
- [x] 3.2 Run `ctest --test-dir out/build/x64-windows -R psx --output-on-failure` (includes `psx_test_cpu` TTY coverage); verify all tests pass (20/20 on the reverted tree)
- [x] 3.3 Run at least five alternating pairs with `tools/bench_interpreter_pairs.py --path all` (or nocache equivalent); verify >=1.10x median improvement and record min/max; do not claim JIT-on game improvement — measured instead on JIT-off Crash (1.029x) and LW-ROM nocache (1.032x) because the ALU workload contains no memory ops; BELOW FLOOR, outcome recorded in design.md
- [x] 3.4 Run three clean Release builds of the `psx` target before/after; verify post-change median within 1.10x of baseline per `BENCHMARK.md` — skipped per user direction (clean-build timing not wanted)
- [x] 3.5 Record paired medians, differential-test results, and outcome in `design.md`; run clang-format on changed files and verify no violations — outcome recorded in design.md Measured Result; no code retained to format

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived result.
