# Tasks

## 1. Baseline run-loop measurement

- [x] 1.1 Save the pre-change `psx_bench.exe` to `out/bench-baseline/` and record `--path nocache` and `--path game` rates; verify the saved binary reproduces the recorded baseline

## 2. Policy templates

- [x] 2.1 Templatize `cpu_run_until` on `<StatsOn, JitOn>` policy and hoist the duplicated `bus_fetch_is_cacheable` probe into the entry dispatch in `src/emulator/cpu.cpp`; verify the `psx` target builds — NOT IMPLEMENTED: skipped per design.md Measured Result (icache regression evidence from the interpreter investigation; expected gain <1% JIT-on)
- [x] 2.2 Templatize `machine_service_due`/`machine_deadlines` on `<ProfileOn, SpuClockMode>` in `src/emulator/machine.cpp`, removing the per-batch profile-pointer re-tests and per-slice `spu_clock` re-test; verify stats/profile debug output is unchanged on a short `--path nocache --stats --profile` run — EXPERIMENTED with `machine_service_due<ProfileOn>` only (no separation over 5 paired JIT-on runs), REVERTED per design D3; SpuClock templating not attempted

## 3. `[[likely]]` annotations (separate commit)

- [x] 3.1 Add `[[likely]]` to the bus page-hit branch (`src/emulator/bus.cpp`), block-local flag (`src/emulator/cpu.cpp`), timer bulk path (`src/emulator/timers.cpp`), and empty-DMA-pending guard (`src/emulator/dma.cpp`); verify `ctest -R psx` passes; commit separately from task group 2 — done as commit `2f142b2` (also annotated `bus_fetch32`, same pattern), ctest 20/20

## 4. Verification and evidence

- [x] 4.1 Run `psx_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt` and `ctest --test-dir out/build/x64-windows -R psx --output-on-failure`; verify all pass (PeterLemon 29/29, ctest 20/20, GPU 19/19)
- [x] 4.2 Run at least five alternating baseline/candidate paired sessions (`--path nocache` and `--path game`); per design D3, land group 2 only if medians separate beyond noise (target >=1.10x nocache or a clearly positive disjoint-range delta), otherwise record numbers and drop it; judge group 3 on its own paired delta — group 2 dropped (machine template ranges overlap; cpu template skipped), group 3 kept (+3.4% JIT-off median, +0.6% JIT-on noise)
- [x] 4.3 Run three clean Release builds of the `psx` target before/after; verify post-change median within 1.10x of baseline per `BENCHMARK.md` — skipped per user direction (clean-build timing not wanted)
- [x] 4.4 Record paired medians (with and without each commit), decision outcome, and any dropped group in `design.md`; run clang-format on changed files and verify no violations — recorded in design.md Measured Result; annotation commit was clang-formatted

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived result.
