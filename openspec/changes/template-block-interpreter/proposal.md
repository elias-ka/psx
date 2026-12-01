# Proposal

## Why

The scheduled block interpreter is the correctness reference for the cached
execution paths and still runs the whole game when the JIT is off, but it pays
runtime width/sign dispatch and per-op `Cpu` state round-trips on every
instruction. The archived turbo work deferred the bounded template and
local-state work that removes this overhead; this change picks it up without
reopening the JIT rewrite.

## What Changes

- Replace the runtime width/sign switch in the interpreter's load and store
  path with a fixed template set: `load<1,false>`, `load<1,true>`,
  `load<2,false>`, `load<2,true>`, `load<4,false>`, and the three matching
  width-only stores. The cold runtime dispatcher (`cpu_jit_load`/`cpu_jit_store`)
  keeps its signature and calls the fixed instantiations.
- Make `cpu_run_block` a local-state runner for the common ALU, shift, logic,
  immediate, branch, and jump ops, synchronizing to `Cpu` only at helper calls,
  exceptions, device boundaries, and block end. Complex ops keep the existing
  handlers.
- Instantiate the block runner for blocks with and without side exits, so the
  common no-side-exit shape drops the per-op side-exit test.
- Keep the specialization set explicitly bounded. There is no template per
  `BlockOp`, no template metaprogramming in headers, and no new dispatch table.
- Add differential coverage that runs every cached op through the specialized
  path and compares registers, HI/LO, PC, pending loads, exceptions, and cycles
  with single-step execution.
- Measure compile-time impact and interpreter throughput. The scheduled block
  path must improve by at least 1.12x against an interleaved pre-change baseline
  on the documented ALU workload, with the improvement recorded before any
  durable floor is raised.

Out of scope: JIT code generation, register allocation, fastmem, block-cache
layout, device timing, trace/block policies, and any per-opcode template family.
Hardware behavior stays as documented in `ps1_docs/cpu/cpuspecifications.md`,
`ps1_docs/gpu/`, and the existing specs.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- `emulator/block-execution`: adds the specialized interpreter path, its
  bounded-instantiation contract, and its equivalence requirements.
- `platform/build-config`: adds the paired interpreter-throughput measurement
  and the compile-time budget for the specialization.

## Impact

- `src/emulator/cpu.cpp`, `src/emulator/cpu.h`: templated load/store helpers,
  local-state block runner, and helper synchronization points.
- `src/emulator/block_cache.h`, `src/emulator/block_cache.cpp`: only if cached
  op metadata needs the width/sign class recorded; no layout change is planned.
- `src/tests/test_base.cpp`: block-versus-single-step differential cases and
  early-stop comparisons.
- `openspec/specs/emulator/block-execution/spec.md` and
  `openspec/specs/platform/build-config/spec.md`: requirement and floor updates.
- No new dependencies, no arena or memory-layout changes, and no public CLI
  change.
