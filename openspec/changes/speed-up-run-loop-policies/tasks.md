# Tasks

## 1. Baseline run-loop measurement

- [ ] 1.1 Save the pre-change `psx_bench.exe` to `out/bench-baseline/` and record `--path nocache` and `--path game` rates; verify the saved binary reproduces the recorded baseline

## 2. Policy templates

- [ ] 2.1 Templatize `cpu_run_until` on `<StatsOn, JitOn>` policy and hoist the duplicated `bus_fetch_is_cacheable` probe into the entry dispatch in `src/emulator/cpu.cpp`; verify the `psx` target builds
- [ ] 2.2 Templatize `machine_service_due`/`machine_deadlines` on `<ProfileOn, SpuClockMode>` in `src/emulator/machine.cpp`, removing the per-batch profile-pointer re-tests and per-slice `spu_clock` re-test; verify stats/profile debug output is unchanged on a short `--path nocache --stats --profile` run

## 3. `[[likely]]` annotations (separate commit)

- [ ] 3.1 Add `[[likely]]` to the bus page-hit branch (`src/emulator/bus.cpp`), block-local flag (`src/emulator/cpu.cpp`), timer bulk path (`src/emulator/timers.cpp`), and empty-DMA-pending guard (`src/emulator/dma.cpp`); verify `ctest -R psx` passes; commit separately from task group 2

## 4. Verification and evidence

- [ ] 4.1 Run `psx_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt` and `ctest --test-dir out/build/x64-windows -R psx --output-on-failure`; verify all pass
- [ ] 4.2 Run at least five alternating baseline/candidate paired sessions (`--path nocache` and `--path game`); per design D3, land group 2 only if medians separate beyond noise (target >=1.10x nocache or a clearly positive disjoint-range delta), otherwise record numbers and drop it; judge group 3 on its own paired delta
- [ ] 4.3 Run three clean Release builds of the `psx` target before/after; verify post-change median within 1.10x of baseline per `BENCHMARK.md`
- [ ] 4.4 Record paired medians (with and without each commit), decision outcome, and any dropped group in `design.md`; run clang-format on changed files and verify no violations

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived result.
