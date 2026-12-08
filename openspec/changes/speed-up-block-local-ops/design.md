# Design

## Context

The scheduled path runs `cpu_run_block`, which classifies each cached op as
local or non-local in the hot loop. Local ops keep their architectural
bookkeeping in a stack-local `BlockState`; memory, coprocessor, multiply/divide,
and other cold ops synchronize that state back to `Cpu` and use the existing
handler switch.

The archived `2026-12-04-template-block-interpreter` change already specialized
the ALU/branch ops, skip their exception and pending-load tests, and rejected
localizing the memory path because it regressed to about 41M cycles/s. This
change removes redundant work that remained in the local path.

## Profiling baseline

Rayman (Europe), BIOS `SCPH-102B.BIN`, 3,000 fields, JIT off:

| Tier | Share | Cycles/s |
| --- | ---: | ---: |
| block | 64% | 151-199M |
| precise | 12% | 55-76M |
| scheduler | 22% | - |
| raster | 1.4% | - |

Crash Bandicoot (USA) and Symphony of the Night (USA) show the same shape:
block 66.7% / 65.5%, scheduler 16.9% / 17.3%, raster 8.7% / 12.7%.

The Rayman op histogram over 3,000 fields (719M ops) is:

| Op | Count | TSC/op |
| --- | ---: | ---: |
| Nop | 215.4M | 19.6 |
| Lw | 142.9M | 70.5 |
| Bne | 85.6M | 24.1 |
| Addiu | 60.1M | 26.8 |
| Sw | 49.9M | 60.9 |
| Slt | 40.8M | 20.6 |
| Lui | 46.7M | 22.1 |
| Jal | 5.3M | 22.0 |

Nop runs are 29.8M of length 1 and 81K of length 2 in 1,000 fields; only one
run of 20 was seen. The average block length is 6.4 ops, so block entry/exit
overhead also matters.

## Decisions

### D1 - Mark local ops at build time

`BLOCK_OP_LOCAL` uses the free bit 5 of `CachedOp::flags`. `decode_cached_op`
sets it from the same `LOCAL_LOW` mask that the runner used. The hot loop
becomes one `test BYTE PTR [op+flags], BLOCK_OP_LOCAL` instead of a 64-bit
`movabs`, variable shift, and test per op.

### D2 - Defer block-boundary state

Local ops cannot take an exception, branch to a new instruction without using
the branch handler, or queue a load. The runner therefore no longer writes
`current_pc`, `exception_taken`, `in_delay_slot`, or `cycles` for every local
op:

- `current_pc` is materialized at a side exit and at normal block end, and the
  current op's PC is passed to `Jalr`/`Jal`/`Regimm` for their link value.
- `exception_taken` is cleared once at block entry; a non-local op still clears
  or sets it through `step_cached_op`.
- `in_delay_slot` is only observable to `take_exception`, which local ops
  cannot reach. `step_cached_op` derives it from `delay_next` before any cold
  handler.
- `cycles` is set at block end or side exit; local fetch cycles are added
  directly to `cycles_total`.

### D3 - Keep the memory path alone

The profile shows Lw/Sw as the largest cost after Nop, but the earlier change
already measured the local-state memory path at roughly half the ALU-local
rate. This change does not retry it.

## Rejected alternatives

- **A dedicated Nop fast path before the local check.** It adds a branch to
  every op. Rayman regressed from 13.4s to 15.6-16.7s and the block tier fell
  from 198.5M to 159.9M cycles/s. The branch and register-allocation change cost
  more than the skipped switch.
- **Conditional pending-load bookkeeping.** Only copying the pending load when
  it is valid adds a data-dependent branch to every local op. Rayman's flag
  build measured a 200.6M median against 192.8M for the conditional version;
  the branch was not worth the saved stores.

## Measured result

Paired block-tier measurements, baseline binary versus candidate, alternating
run order:

| Workload | Baseline median | Candidate median | Change |
| --- | ---: | ---: | ---: |
| Rayman, 3 pairs | 187.8M cycles/s | 194.1M cycles/s | +3.3% |
| Crash, 3 pairs | 186.9M cycles/s | 193.9M cycles/s | +3.8% |
| SotN, 2 pairs | 158.2M cycles/s | 165.5M cycles/s | +4.6% (pair changes +1.8%, +8.9%) |

The ALU manifest through `tools/bench_interpreter_pairs.py` measured a 1.234x
scheduled median (62.1M to 76.6M cycles/s over five pairs), but the host was
noisy; the game block-tier numbers are the more conservative result.

`ctest -R psx` passes 20/20, including the block-versus-single-step differential
suite, the PeterLemon manifest (29/29), JaCzekanski CPU/GTE (3/3), and the
GPU/SPU suites.

## Risks / Trade-offs

- `state.cycles` must only be overwritten at block end when the last op is
  local; a non-local op leaves the fetch-plus-data cycle count from
  `step_cached_op`. The final code checks `BLOCK_OP_LOCAL` for both the normal
  and side-exit paths.
- `state.current_pc` must be exact for the differential tests; it is set to the
  last executed op at block end, to the side-exit op on a side exit, and left
  to `step_cached_op` when a block stops early.
