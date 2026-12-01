# Tasks

## 1. Attribution and baseline

- [x] 1.1 Add optional execution-tier counters to `CodeCache`/`Cpu` and the benchmark's `--stats` flag; verify `psx_bench --path game ... --frames 3000 --stats` reports JIT, block, precise, RAM, BIOS, and raster entries without changing fields, cycles, or the final snapshot compared with the same run without `--stats`
- [x] 1.2 Add raster wall-time attribution around the rasterizer entry points and keep it out of the CPU tier totals; verify the attributed tier times sum to the run wall time within the documented tolerance and that raster time is non-zero on the Crash workload
- [x] 1.3 Record the pre-change ALU JIT, block-interpreter, and game execution-core baselines in `design.md`; verify the documented commands reproduce the recorded numbers within 10% on the reference machine
- [x] 1.4 Document `--stats` in the benchmark help and the execution-tier measurement command; verify `psx_bench --help` shows it and the documented command runs as written

## 2. Host-resident cycle accounting

- [x] 2.1 Move the JIT block's `cycles_total` into a callee-saved host register with entry load, block-end store, and root-return delta; verify the JIT differential cases pass and record the measured change (cycle batching is an enabler; the 1.5x per-op gate is carried by the register-cache stage)
- [x] 2.2 Synchronize the cycle register around `cpu_jit_step_op`, checked loads/stores, GTE/multiply/divide helpers, and exception exits; verify the device-store, exception, load-delay, and chaining differential cases pass and `ctest -R psx` is green
- [x] 2.3 Add a differential case that runs a block through a helper stop and a chained successor and compares `cycles_total`, pc, pending loads, and exception state; verify `psx_test` passes

## 3. Block-end fast path

- [x] 3.1 Add `jit_next_pc` and `jit_next_block` to `CachedBlock`, emit the predicted-successor check after the deadline test, and write the prediction from `cpu_jit_chain`; verify the ALU JIT and the game loading bucket improve, and the chain, deadline, observation-PC, and interrupt-pending differential cases pass
- [ ] 3.2 Clear predictions when `code_cache_build` rebuilds a block and when the run discards compiled code; add a test that reuses a block slot and verifies the stale prediction is rejected; verify the generation-flush and code-overwrite JIT tests pass
- [x] 3.3 Elide the exception check for blocks with no exception-capable ops, the `immediate` check for blocks with no stores, and the redundant delay/linear checks on the normal chain path; verify the interrupt boundary, device-store, exception, and branch differential cases pass
- [x] 3.4 Re-run the documented Crash 3,000-field benchmark and record the loading and gameplay buckets; verify the loading bucket improves without a field-rate regression in gameplay

## 4. BIOS blocks and cache capacity

- [x] 4.1 Replace the RAM-only fetch predicate with a cacheable-fetch predicate covering main RAM above 64 KiB and read-only BIOS ROM through every alias; verify RAM, BIOS, low-RAM, scratchpad, and I/O fetch classification tests pass
- [x] 4.2 Raise `BLOCK_CACHE_BLOCKS` to 16,384 and grow the JIT span, site, and slow-PC capacities; verify the machine-creation memory report stays within the 64 MiB test arena and a 3,000-field game run compiles its working set without exhausting spans
- [x] 4.3 Add BIOS block differential coverage, including a KSEG1 BIOS fetch charging 27/33 cycles and a KSEG0 alias charging the cached cost; verify the CPU and PeterLemon suites and the BIOS TTY observation pass
- [ ] 4.4 Measure the Crash boot and gameplay buckets with BIOS blocks enabled; verify game execution-core throughput reaches at least 2x the recorded baseline and record the result in `design.md`

## 5. Register cache and direct window access

- [x] 5.1 Add block liveness metadata in `block_cache.cpp` and a host-register mapping with spill/reload in the JIT; verify the ALU and game JIT differential cases pass and no block-end state changes
- [x] 5.2 Integrate loads, immediate-load commits, delayed loads, load cancellation, and `r0` rules with the cache; verify the load-delay, pending-load, `r0`, and `LWL`/`LWR` differential cases pass
- [ ] 5.3 Add direct RAM, BIOS-read, and scratchpad accesses with the five-byte patch slot and the shortened address guard; verify the fastmem differential cases, misaligned accesses, and the RAM/BIOS/scratch cost tests pass
- [x] 5.4 Add the slow-stub flush-and-return path for I/O, unmapped, misaligned, and device-store accesses; verify the device-store, device-load, bus-error, and exact-pc/cycle differential cases pass
- [ ] 5.5 Run the ALU JIT and the documented Crash 3,000- and 9,000-field runs with `--stats`; verify ALU JIT is at least 900M cycles/s and game execution-core throughput is at least 3x the recorded baseline, then record both in `design.md`

## 6. Specialized block interpreter and helper tail

- [ ] 6.1 Add a local-state `cpu_run_block` runner for common ALU, shift, logic, branch, jump, and immediate ops, syncing to `Cpu` only at helpers and exceptions; verify the block-vs-single-step differential cases and `psx_test_cpu --jit off` pass
- [ ] 6.2 Add the width/sign `if constexpr` load/store specializations and the cold `consteval` op metadata; verify `psx_bench --path scheduled --cycles 20000000` reaches at least 100M cycles/s and a clean build time does not regress materially
- [ ] 6.3 Add the dedicated GTE command helper and nop-elision handling; verify the GTE conformance suite, GPU manifests, SPU manifests, and the block-interpreter rate remain green
- [ ] 6.4 Evaluate `lui` + `ori`/`addiu` constant folding and dead result-only ALU op removal; land it only if the benchmark shows a measurable gain and the differential state comparison stays exact

## 7. Integration and validation

- [ ] 7.1 Build `psx`, `psx_sdl`, `psx_bench`, and all test binaries with the Release preset; verify no warnings from the changed files
- [ ] 7.2 Run `ctest -R psx`, the PeterLemon CPU manifest, the GPU manifest, and the SPU manifests; verify every suite passes with the JIT on and off
- [ ] 7.3 Run the documented Crash 9,000-field workload with `--stats`; verify the execution-core floors, report the field rate and per-bucket numbers, and record the results in `design.md`
- [ ] 7.4 Compare the N. Sanity Beach snapshot and the textured-polygon pixel-tag dump against the pre-change references; verify both are byte-identical
- [ ] 7.5 Verify the final tree changes only the CPU/JIT/bus/benchmark files listed in the proposal; commit each stage separately and confirm the history contains no mixed-purpose commits

## 8. Contingency: extended blocks

- [ ] 8.1 If stages 2-6 miss the game CPU gate, compile fall-through across conditional branches with side exits and a separate side-exit resolver; verify the gate and every differential case before enabling it by default
- [ ] 8.2 If the gate is still short after 8.1, measure which tier and subsystem dominate the remaining time and record the result before adding scope

## Workflow follow-up

- Archive the change after the implementation, benchmark evidence, and spec deltas are reviewed.
- Update the main specs from the deltas and verify `openspec validate turbo-cpu-core --strict` passes before archiving.
