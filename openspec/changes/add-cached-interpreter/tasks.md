# Tasks

## 1. Baseline and measurement

- [x] 1.1 Add a `psx2_bench` target that loads a documented self-contained PS-EXE, runs a fixed emulated-cycle budget through a `machine_step` loop, and reports emulated cycles, wall seconds, and cycles per second. Verify: `cmake --build --preset x64-windows-rel --target psx2_bench` succeeds and the documented command prints a nonzero rate.
- [x] 1.2 Add per-subsystem wall-time counters (CPU, timers, other devices, GPU) behind a benchmark `--profile` mode so the timer share of the baseline is visible. Verify: a profile run on the reference machine reports each share and the shares sum to approximately the total.
- [x] 1.3 Record the benchmark command, workload, baseline rate, and subsystem shares in `BENCHMARK.md`. Verify: the documented command reproduces the recorded rate on the reference machine.

## 2. Scheduled machine loop

- [x] 2.1 Add `code_generation` and `immediate` to `Bus`, bump the generation from `bus_rebuild_pages` and the cache-control write at `FFFE0130h`, and set `immediate` from device-register writes. Verify: `psx2_test` checks that a cache-control write bumps the generation and sets `immediate`, a mapping change bumps it, and a scratchpad store does neither.
- [x] 2.2 Add the machine watch-PC list with the sideload hook and the KSEG0/KSEG1 TTY call sites, plus an add API for the harness. Verify: a `psx2_test` case stops before a registered address and resumes at the same PC.
- [x] 2.3 Add next-deadline helpers for the GPU line, SPU sample, and DMA event from the device state. Verify: `psx2_test` checks the helpers against known accumulator and timer values, including an idle DMA.
- [x] 2.4 Implement `machine_run(machine, cycle_limit, stop_on_frame)` with the event table, minimum-deadline selection, service order, exact per-device deltas, and `stop_on_frame`. Verify: `psx2_test` covers a field-cadence run (within one block of the documented duration), an SPU sample boundary, a DMA deadline, and a cycle budget.
- [x] 2.5 Add immediate-event service for DMA starts and interrupt acknowledgements, and run it before the next CPU block. Verify: a `psx2_test` case writes CHCR and observes the transfer start before the following block.
- [x] 2.6 Convert `HARNESS_DEFAULT_BUDGET` and the CPU/PeterLemon/SPU runner budgets to emulated cycles and recalibrate the manifest values from measured runs. Verify: every suite completes within its budget and `--help` documents the unit.
- [x] 2.7 Route the windowed and headless loops in `main.cpp` and the CPU/PeterLemon/SPU/GPU runners through `machine_run`, with watch PCs for the sideload hook and TTY sites. Verify: BIOS boot reaches the sideload hook, and the PeterLemon, amidog, SPU, and GPU suites pass.
- [x] 2.8 Keep `machine_step` unchanged and keep its precise tests passing. Verify: the existing field-duration and per-instruction cycle assertions in `psx2_test` still pass.
- [x] 2.9 Measure the scheduled path with `cpu_step` only and record the fan-out gain and timer share in `BENCHMARK.md`. Verify: the benchmark reports the phase-1 rate next to the baseline.

## 3. Block cache

- [x] 3.1 Add `block_cache.{h,cpp}` with the block and op layouts, arena initialization, machine reset handling, direct-mapped lookup, tag comparison, and generation validation. Verify: `psx2_test` covers a hit, a tag miss, and a generation miss, and confirms no allocation occurs during a lookup.
- [x] 3.2 Implement the block builder: RAM-only fetch, dense op-id classification, and precomputed operands, sign-extended immediates, branch targets, `jal` link, GTE command and cycles, and per-op fetch cost. Verify: a `psx2_test` builder case decodes a small RAM program and checks ids, operands, and targets; a BIOS or I/O fetch returns no block.
- [x] 3.3 Implement builder boundaries: observation-PC exclusion, branch plus delay-slot reservation, maximum op count, `rfe` and COP0 SR termination, and the stop-before-unrepresentable rule. Verify: builder tests cover a branch at the op limit, a watch PC in the middle, and an SR write.
- [x] 3.4 Implement `cpu_run_block` with the exact existing per-op cycle publication, pending-load publication and cancellation, delay-slot flags, and exception epilogue. Verify: a differential `psx2_test` compares `Cpu` state and consumed cycles against `cpu_step` across ALU, load-delay, branch, overflow, and address-error sequences.
- [x] 3.5 Implement `cpu_run_until` with block lookup, the delay-slot and non-RAM single-step fallback, the deadline budget, observation-PC stop, and immediate-event stop. Verify: `psx2_test` covers a delay-slot entry, a BIOS fetch, a watch PC, and an immediate store.
- [x] 3.6 Wire flush invalidation through `FFFE0130h`, machine reset, and `psx_exe_load`, and add a self-modifying-code program that writes instructions, flushes, and executes them. Verify: the self-modifying test passes, and a reset or host load never reuses a stale block.
- [x] 3.7 Implement the immediate store exit for device writes and verify the DMA-start and interrupt-acknowledge behavior on the block path. Verify: the CD-ROM/DMA `psx2_test` cases and a CHCR write case pass.
- [x] 3.8 Add a paranoid verification mode that re-fetches and compares block words on entry. Verify: a no-flush code modification is caught in paranoid mode and the normal build does not enable the check.
- [x] 3.9 Run every suite on the scheduled block path and fix regressions. Verify: `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`, the PeterLemon manifest, the amidog suite, the SPU suite, the GPU suite, and BIOS boot all pass.
- [x] 3.10 Measure the block path against the phase-1 scheduled path and record the gain in `BENCHMARK.md`. Verify: the benchmark reports the phase-2 rate and ratio.

## 4. Static load-delay specialization

- [x] 4.1 Extend the builder with successor register-read and register-write analysis and per-load delay modes (immediate, delayed, cancel, merge base). Verify: builder tests cover all four modes.
- [x] 4.2 Implement immediate commit, delay-slot cancellation, and the `LWL`/`LWR` merge base in the block runner. Verify: the differential test passes and the PeterLemon load/store tests (`LB`, `LH`, `LW`, `LWL`, `LWR`, `SB`, `SH`, `SW`) pass.
- [x] 4.3 Measure the specialization gain and record it in `BENCHMARK.md`. Verify: the benchmark reports the phase-3 rate next to phase 2.

## 5. Benchmark and acceptance

- [x] 5.1 Extend `psx2_bench` to run both the precise and scheduled paths on the same documented workload and print the scheduled-to-precise ratio. Verify: a single command prints both rates and the ratio.
- [x] 5.2 Document the final command, workload, reference-machine baseline, and ratio in `BENCHMARK.md`. Verify: the documented command runs as written.
- [x] 5.3 Confirm the scheduled block path reaches at least 1.25x the precise path on the reference machine and that every suite is green. Verify: the benchmark output meets the ratio and `ctest` reports no failures.

## 6. BIOS shell regression

- [x] 6.1 Set `current_pc` to the block entry before the scheduled interrupt check so EPC and BD identify the interrupted instruction. Verify: the `psx2_test` block-entry interrupt EPC case passes and the BIOS shell no longer prints VSync timeouts.
- [x] 6.2 Service passed device deadlines when a scheduled run stops at a watch PC, and acknowledge watch PCs instead of single-stepping them. Verify: a TTY-heavy BIOS boot keeps VBlank IRQs and the full suite stays green.
- [x] 6.3 Re-run the full suite and the headless BIOS check. Verify: `ctest` passes and `psx2 --headless SCPH1001.BIN` runs past ResetCallback without VSync timeouts.

## Workflow follow-up

- Archive the change after review and confirm the archived specs reflect the implemented behavior.
- Re-run the benchmark after archive and update `BENCHMARK.md` if the reference-machine numbers changed.
