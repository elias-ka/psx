# Design

## Context

See `proposal.md`. In the cached-block runner (`src/emulator/cpu.cpp`),
each load/store pays `block_state_store` + `step_cached_op` (a second
opcode switch in `cpu_jit_execute_cached` that reconstructs `InstFields`
and re-derives the sign-extended immediate already computed at decode)
+ `queue_load`/load-mode branches + `block_state_load`. Predecoded ops
already carry `rs`/`aux` and the load mode is per-op
(`BLOCK_LOAD_IMMEDIATE`/`DELAYED`/`CANCEL`). The block-execution spec
bounds specialization to width/sign memory classes and forbids
per-opcode instantiation; this design stays inside that bound. State is
the existing stack `BlockState`; no allocation changes.

## Goals / Non-Goals

- Execute memory ops directly on `BlockState` for the immediate case:
  no state round-trip, no second switch, no `InstFields` reconstruction,
  no queue/commit dance.
- Preserve the sync contract: pending load, delay slot, and
  `bus->immediate` exits behave exactly as today.
- Non-goals: JIT paths, ALU local ops, precise stepping, block-cache
  eviction/policy.

## Decisions

### D1 - Width/sign class handlers on BlockState (template deviation)

`load_class<Width, Sign>` (7) and `store_class<Width>` (5) tiny handlers
take `BlockState*` + predecoded op and perform the bus access via the
existing templated bus helpers, applying the result to `BlockState`
registers directly when the op's load mode is immediate. Delayed/cancel
loads keep today's queue path. This is the justified template deviation:
the spec already bounds specialization to these classes, bodies are
tiny, and bus width/sign is compile-time in the helpers being called.

### D2 - Sync only at existing boundaries

State syncs back to `Cpu` exactly where the current code syncs: on
fault/`bus->immediate` (device stores exit the block), on
exception/delay-slot transitions, and at block end. The handlers never
commit a delayed load early and never write `r0` nonzero, matching
today's `set_gpr(0,0)` invariant.

### D3 - Differential verification before bench claims

The ALU bench cannot see correctness. Gate order: PeterLemon CPU
manifest (`psx_test_peterlemon`), `psx_test_cpu` TTY suite, cpu-harness
ROMs, then paired interpreter bench
(`tools/bench_interpreter_pairs.py`, >=5 pairs, floor 1.10x median on
`--path nocache`/all). JIT-on game rates are expected unchanged (block
tier ~0.2% of frame) and are not acceptance criteria.

## Rejected Alternatives

- Per-opcode template dispatch: forbidden by the block-execution spec
  and still a switch at runtime.
- Keep `step_cached_op` but skip the copies: the switch and queue
  semantics are the cost, not only the copies.
- Extend the JIT instead: out of scope; interpreter is the reference path.

## Measured Result — NOT LANDED (below floor, reverted)

Variants tried, in order (all 29/29 on PeterLemon after the mask fix
below; JIT-off Crash 3,000 fields, counterbalanced paired medians):

| Variant | Ratio vs baseline |
| --- | ---: |
| Handlers force-inlined in runner (sync-in + `load_bus`) | 0.71x |
| Outlined `block_execute_mem_class` (sync-in + `load_bus`) | 0.90x |
| Outlined, direct BlockState handlers (sync on fault only) | 1.03x |
| Same + force-inlined outlined fn | 0.74x |
| Same (final) + handlers force-inlined inside outlined fn | 1.029x game, 1.032x LW-ROM nocache |

The old path's BlockState copies are optimized away by LTO inlining, so
sync-based variants pay real memory traffic the baseline does not; the
direct-handler variant avoids copies but still only reaches ~1.03x
because the baseline execute switch was already cheap. Forcing the
whole mem path into the runner loop regresses badly (I-cache), in both
sync and direct forms. The documented ALU bench workload contains no
memory ops and cannot measure this change; the LW PeterLemon ROM under
`--path nocache` and JIT-off Crash agree at ~1.03x tier/end-to-end.

Correctness note: the first implementation used a hand-computed
BlockOp id mask that was off by one (Lb is id 50), capturing the
unaligned ops instead; PeterLemon caught LW/SW UNKNOWN. Fixed by
switching classification to an enum switch. Final direct-handler
version passed PeterLemon 29/29.

Decision (user-confirmed): revert. ~3% JIT-off-only does not justify
duplicating `load_bus`/`store_bus` fault logic or the new sync contract
in the runner. Revisit only if the block interpreter's share grows
(e.g. JIT unavailable on a target platform).

## Risks / Trade-offs

- [State-sync-on-exception bug: lost pending load or delay slot] ->
  highest-risk item in this proposal set; differential suites in D3 run
  before any bench claim, and handlers commit only for immediate loads.
- [Gain confined to JIT-off runs] -> accepted explicitly; the proposal
  targets the reference/fallback path only.
- [Code growth] -> 12 tiny class bodies; clean-build budget applies.

## Migration Plan

Single cpu.cpp commit after verification; reverting restores the
store/step/load round-trip. No format/state migration.
