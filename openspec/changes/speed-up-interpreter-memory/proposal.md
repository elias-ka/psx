# Proposal

## Why

Every load/store inside a cached block in the block interpreter pays two
`BlockState`<->`Cpu` copies, a second opcode switch that reconstructs
`InstFields` from the predecoded op, and the pending-load queue/commit
dance even when the load mode is immediate
(`src/emulator/cpu.cpp` local runner). The JIT is unaffected, but the
interpreter is the correctness reference path and the fallback on hosts
without JIT/fastmem, and its paired-bench gate is 1.10x: the shipped
specialized interpreter measured 1.130x, so remaining per-memory-op
overhead is the largest interpreter-side cost still on the table.

## What Changes

- Dispatch memory ops by width/sign class (`load_class<Width, Sign>`,
  `store_class<Width>`) operating directly on `BlockState` with the
  predecoded `rs`/`aux`, committing immediately for
  `BLOCK_LOAD_IMMEDIATE` loads.
- Sync state to `Cpu` only at the existing helper boundaries: fault,
  `bus->immediate` device access, or exception/delay-slot exit.
- No per-opcode instantiation; classes stay within the bound the
  block-execution spec already allows.

Internal optimization, no guest-visible change; `skip_specs: true`.
Out of scope: JIT emitter, ALU local ops, precise `machine_step` path.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- None. Instruction semantics, load-delay behavior, and exceptions are
  unchanged.

## Impact

- Affected subsystem: emulator CPU block interpreter
  (`src/emulator/cpu.cpp`, possibly `src/emulator/block_cache.h`).
- Reference: `ps1_docs/cpu/index.md` (R3000A load-delay semantics,
  behavior unchanged).
- Verification: PeterLemon CPU manifest, `psx_test_cpu`, `ctest -R psx`,
  paired interpreter bench (`tools/bench_interpreter_pairs.py`).
