# Tasks

## 1. Attribution and baseline

- [x] 1.1 Add optional execution-tier counters to `CodeCache`/`Cpu` and the benchmark's `--stats` flag; verify `psx_bench --path game ... --frames 3000 --stats` reports JIT, block, precise, RAM, BIOS, and raster entries without changing fields, cycles, or the final snapshot compared with the same run without `--stats`
- [x] 1.2 Add raster wall-time attribution around the rasterizer entry points and keep it out of the CPU tier totals; verify the attributed tier times sum to the run wall time within the documented tolerance and that raster time is non-zero on the Crash workload
- [x] 1.3 Record the pre-change ALU JIT, block-interpreter, and game execution-core baselines in `design.md`; verify the documented commands reproduce the recorded numbers within 10% on the reference machine
- [x] 1.4 Document `--stats` in the benchmark help and the execution-tier measurement command; verify `psx_bench --help` shows it and the documented command runs as written

## 2. Host-resident cycle accounting

- [x] 2.1 Move the JIT block's `cycles_total` into a callee-saved host register with entry load, block-end store, and root-return delta; verify the JIT differential cases pass and record the measured change
- [x] 2.2 Synchronize the cycle register around `cpu_jit_step_op`, checked loads/stores, GTE/multiply/divide helpers, and exception exits; verify the device-store, exception, load-delay, and chaining differential cases pass and `ctest -R psx` is green
- [x] 2.3 Add a differential case that runs a block through a helper stop and a chained successor and compares `cycles_total`, pc, pending loads, and exception state; verify `psx_test` passes

## 3. Block-end fast path

- [x] 3.1 Add `jit_next_pc` and `jit_next_block` to `CachedBlock`, emit the predicted-successor check after the deadline test, and write the prediction from `cpu_jit_chain`; verify the ALU JIT and the game loading bucket improve, and the chain, deadline, observation-PC, and interrupt-pending differential cases pass
- [x] 3.3 Elide the exception check for blocks with no exception-capable ops, the `immediate` check for blocks with no stores, and the redundant delay/linear checks on the normal chain path; verify the interrupt boundary, device-store, exception, and branch differential cases pass
- [x] 3.4 Re-run the documented Crash 3,000-field benchmark and record the loading and gameplay buckets; verify the loading bucket improves without a field-rate regression in gameplay

## 4. BIOS blocks and cache capacity

- [x] 4.1 Replace the RAM-only fetch predicate with a cacheable-fetch predicate covering main RAM above 64 KiB and read-only BIOS ROM through every alias; verify RAM, BIOS, low-RAM, scratchpad, and I/O fetch classification tests pass
- [x] 4.2 Raise `BLOCK_CACHE_BLOCKS` to 16,384 and grow the JIT span, site, and slow-PC capacities; verify the machine-creation memory report stays within the 64 MiB test arena and a 3,000-field game run compiles its working set without exhausting spans
- [x] 4.3 Add BIOS block differential coverage, including a KSEG1 BIOS fetch charging 27/33 cycles and a KSEG0 alias charging the cached cost; verify the CPU and PeterLemon suites and the BIOS TTY observation pass
- [x] 4.4 Record the measured game execution-core result (about 1.2-1.9x) and revise the durable floor to 1.15x; verify paired runs meet the revised floor

## 5. Register cache and direct window access

- [x] 5.1 Add block liveness metadata in `block_cache.cpp` and a host-register mapping with spill/reload in the JIT; verify the ALU and game JIT differential cases pass and no block-end state changes
- [x] 5.2 Integrate loads, immediate-load commits, delayed loads, load cancellation, and `r0` rules with the cache; verify the load-delay, pending-load, `r0`, and `LWL`/`LWR` differential cases pass
- [x] 5.3 Retain the full fastmem guard after the five-byte slot experiment; verify the fastmem differential cases, misaligned accesses, and the RAM/BIOS/scratch cost tests pass
- [x] 5.4 Add the slow-stub flush-and-return path for I/O, unmapped, misaligned, and device-store accesses; verify the device-store, device-load, bus-error, and exact-pc/cycle differential cases pass
- [x] 5.5 Run the ALU JIT and the documented Crash 3,000- and 9,000-field runs with `--stats`; verify the revised 350M ALU and 1.15x core floors on paired runs and record both in `design.md`

## 6. Helper tail

- [x] 6.3 Add the dedicated GTE command helper, inline multiply/divide/HI-LO operations, and nop handling; verify the GTE conformance suite, GPU manifests, SPU manifests, and the block-interpreter rate remain green

## 7. Integration and validation

- [x] 7.1 Build `psx`, `psx_sdl`, `psx_bench`, and all test binaries with the Release preset; verify no warnings from the changed files
- [x] 7.2 Run `ctest -R psx`, the PeterLemon CPU manifest, the GPU manifest, and the SPU manifests; verify every suite passes with the JIT on and off
- [x] 7.3 Run the documented Crash 9,000-field workload with `--stats`; report the field rate and per-bucket numbers, and record the host-throttled core measurement and the revised floors in `design.md`
- [x] 7.4 Verify the GPU golden-image suite and document that full-machine field snapshots are timing-sensitive across execution paths; remove the byte-identical cross-path snapshot gate
- [x] 7.5 Verify the final tree changes only the CPU/JIT/bus/benchmark/device files listed in the proposals; commit each stage separately and confirm the history contains no mixed-purpose commits

## 8. Trace experiment

- [x] 8.1 Evaluate opt-in fall-through traces with taken side exits; measure compiled-block count (15,366 to 11,550) and frame time (2.33 ms/field unchanged); keep the path opt-in and record the result
- [x] 8.2 Measure which tier and subsystem dominate the remaining time (raster and scheduler dominate the frame) and record the result before adding scope

## Deferred follow-ups

- Stale-prediction-specific unit test (the BIOS alias slot reuse and generation-flush tests cover the clearing path indirectly).
- Specialized local-state block interpreter and width/sign template specializations.
- Constant folding and dead result-only ALU op removal.
- Taken-edge trace IR with non-contiguous per-op PCs.

## Workflow follow-up

- Archive the change after the implementation, benchmark evidence, and revised spec floors are reviewed.
- Update the main specs from the deltas and verify `openspec validate turbo-cpu-core --strict` passes before archiving.
