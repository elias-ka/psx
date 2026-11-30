# Proposal

## Why

The interpreter and JIT dominate wall time on CPU-bound scenes, but the current
JIT leaves most of its theoretical headroom unused. On the reference machine the
ALU workload reaches about 295M emulated cycles/s through the JIT while the
block interpreter reaches 62.7M, yet a full game improves by only about 1.7x
when the JIT is enabled. The gap is structural: every guest instruction performs
a serialized read-modify-write on `Cpu::cycles_total`, guest registers never
leave the `Cpu::gpr[]` array, every block end runs a long check-and-hash
sequence, and BIOS code never enters the block cache at all. Those costs are
paid on the critical path of every emulated instruction.

This change completes the execution-core work that the original JIT design
deferred: host-resident state, a block-local register cache, a predicted
successor path, direct window accesses, and cached BIOS blocks. The hard gate is
3x execution-core throughput: ALU JIT at least 900M cycles/s and game CPU
throughput at least 3x, with end-to-end frame time reported as an outcome rather
than promised.

## What Changes

- **JIT cycle accounting moves into a host register.** `cycles_total` is kept in
  a callee-saved register across a compiled block and synchronized only around
  helper calls and block returns. The per-instruction `add [cycles_total], imm`
  store-forwarding chain is removed.
- **Guest registers get a block-local register cache.** A small host register
  file holds the guest GPRs that are live in the block, with liveness-informed
  spill and reload. Helpers, fault exits, and block boundaries flush dirty
  registers; no guest-visible state changes.
- **Block ends get a predicted-successor fast path.** A compiled block records
  the last resolved successor (guest pc, target block, chain entry). The block
  end checks the tag and jumps directly, and skips checks that static block
  facts prove impossible.
- **Direct window accesses.** The fastmem path uses one physical-range check and
  a five-byte patch slot instead of the segment/mirror/scratch checks and the
  eight-byte NOP sled. Scratchpad data accesses get a direct path, and a slow or
  faulting access flushes the register cache and returns to the scheduler with
  exact state.
- **BIOS ROM becomes cacheable.** Cached blocks and the JIT are built from
  read-only BIOS ROM as well as main RAM. BIOS code keeps its documented fetch
  costs and the existing flush/mapping invalidation contract.
- **The block cache and JIT span tables grow.** The direct-mapped block cache
  grows from 4,096 to 16,384 entries and the span/site capacity grows with it, so
  a real game's working set stops evicting and recompiling hot blocks.
- **The block interpreter becomes template-specialized.** The scheduled
  interpreter keeps pc, cycle, and pending-load state in locals, specializes
  access width and sign with `if constexpr`, and calls the shared handlers only
  for cold or complex ops. This is the fallback path for non-JIT builds and
  cold code.
- **The helper tail shrinks.** GTE commands, multiply/divide, and COP0 moves get
  dedicated JIT helpers instead of re-entering the generic cached-op step.
- **The benchmark attributes time by execution tier.** `psx_bench` reports JIT,
  block-interpreter, precise, BIOS, and raster time so the 3x claim is measured
  on the execution core rather than inferred from frame rate.

Out of scope: rasterizer, SPU, DMA, timers, scheduler, and other device-side
throughput work; a promised 3x end-to-end frame rate on raster-bound scenes; new
dependencies; cycle-accurate micro-timing; BIOS or kernel reverse engineering;
debugger behavior; and any game-specific boot or rendering shim.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- `emulator/jit-execution`: the eligibility rule expands from RAM-only to
  main RAM plus read-only BIOS ROM, the JIT throughput floor rises to 3x the
  current ALU baseline, and block-end/chaining requirements cover the predicted
  successor path.
- `emulator/block-execution`: cached blocks may be built from read-only BIOS
  ROM, and the interpreter requirement covers the specialized local-state
  runner with unchanged architectural results.
- `platform/build-config`: the documented execution-core floors rise to 900M
  ALU cycles/s and 3x game CPU throughput, with the existing field floor kept
  as a separate, reported outcome.
- `testing/game-benchmark`: the benchmark gains execution-tier attribution
  (JIT, block interpreter, precise, BIOS, raster) so CPU throughput can be
  measured independently of rasterization.

## Impact

- `src/emulator/jit_x64.cpp`: host-resident cycle state, register cache,
  predicted successor, direct accesses, BIOS eligibility, helper tail.
- `src/emulator/block_cache.{h,cpp}`: BIOS block eligibility, capacity, link
  metadata, block-build liveness and peephole data.
- `src/emulator/cpu.{h,cpp}`: specialized block interpreter, helper entry
  points, stats hooks.
- `src/emulator/bus.{h,cpp}`: cacheable-fetch classification, scratch/window
  access helpers, checked-access paths used by JIT stubs.
- `src/emulator/machine.cpp`: execution-tier and raster attribution counters.
- `src/tools/benchmark.cpp`: `--stats` reporting and documented floors.
- `src/tests/test_base.cpp` and the CPU/GPU/SPU runners: differential coverage
  for BIOS blocks, register-cache spills, direct accesses, and block ends.
- `ps1_docs/cpu/cpuspecifications.md`, `ps1_docs/system/memorymap.md`,
  `ps1_docs/system/memorycontrol.md`,
  `ps1_docs/kernelbios/file-execute-and-flush-cache.md`, and
  `ps1_docs/cpu/gte/geometrytransformationenginegte.md` define behavior that
  must stay equivalent.
- No public API change. Guest-visible architectural state, cycle totals, device
  effects, and frame contents remain identical; only host execution speed and
  the observation granularity documented by the specs may change.
