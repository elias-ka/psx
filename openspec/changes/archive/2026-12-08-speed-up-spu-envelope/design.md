# Design

## Context

See `proposal.md`. `voice_env_begin` (`src/emulator/spu.cpp` ~92-162)
latches `env_exponential`, `env_decreasing`, `env_never_steps`,
`env_step`, `env_inc` per phase. `voice_env_tick` (~182-238) re-tests
the three flags every tick (24 voices x 44.1 kHz), evaluates the
exponential branches at lines ~189 and ~198 (the latter with a per-tick
division `(step*level)/0x8000`), and tests `env_never_steps` at ~201,
before the counter gate early-return at ~206. Archived profile:
envelope = 14.5% of voice tick, SPU = 10-15% of wall, voice loop =
98.7% of the sample tick. The archived SPU speedup already tried moving
the exponential calculation and regressed ~5% from extra branches on
the common path. Voice state is a fixed array in `Spu`; packing one
`env_mode` byte changes no layout/lifetime contract.

## Goals / Non-Goals

- Remove per-tick mode tests for the latched flags; remove the division
  on all but the exponential-decreasing mode.
- Beat the archived ~5% regression failure mode: the common linear path
  must gain zero added branches.
- Non-goals: sweep tick, noise/PMON splits, `advance==1` history-shift
  special case (archived as inconsistent), mixing/resampling.

## Decisions

### D1 - Packed `env_mode` + `voice_env_tick<Exp, Dec, Never>`

`voice_env_begin` sets `env_mode` (bit0 Exp, bit1 Dec, bit2 Never)
alongside existing fields. The tick dispatches once via switch on
`env_mode` to 8 instantiations; `if constexpr` removes mode tests and,
except `<true,true,*>`, the division. Justified template deviation:
8 tiny bodies, dispatch values proven invariant between phase
transitions in the current latch code.

### D2 - Outlined by default; inlining must earn its place

8 force-inlined copies in `spu_sample_tick` are a code-bloat risk the
archived change avoided. Ship outlined first; inline only if the
isolated A/B shows a further gain. The common attack/linear-decay modes
must not execute more branches than today (regression guard).

### D3 - Isolated A/B gate (archived SPU methodology)

Measure with TSC counters around the sample tick in a 3,000-field game
run, baseline vs candidate interleaved, as in the archived SPU design.
Floor: envelope-tick time improves >=1.10x median with no sample-tick
regression; SPU section of `--path game --profile` not regressed;
`ctest -R psx` SPU tests pass; clean-build within 1.10x. If the gate
fails (as the non-template attempt did), stop and record numbers.

## Rejected Alternatives

- Re-try the archived branch reshuffle: already measured as a regression.
- Combine modes into phase dispatch only: sustain can be any of the 4
  exp/dec combinations, so phase alone does not determine the body.

## Measured Result — NOT LANDED (gate failed, reverted)

Sampled TSC instrumentation (every 16th sample tick, Crash gameplay
6,000 fields, identical `env_calls=2,344,840` on both sides; rdtsc
overhead is equal and dilutes ratios toward 1.0):

| Variant | Env ticks (median, 3 interleaved runs) | vs baseline |
| --- | ---: | ---: |
| Baseline (flag tests) | 39.9M | 1.000x |
| Outlined `voice_env_tick_t` dispatch | 41.2M | 0.97x |
| Force-inlined bodies | 39.2M | 1.006x |

Sample-tick totals are unchanged within noise in both variants. The
flag branches are predictable and cheap, most ticks early-return at the
counter gate, and the exponential-decreasing division path is a small
minority of calls — there is no mode-test cost of consequence to remove,
consistent with the archived non-template attempt regressing ~5% from
the same restructuring. Per D3 the change stops here: instrumentation
and specialization were removed, tree restored (`git status` clean
outside this change's artifacts), SPU ctest suite passes 3/3.

## Risks / Trade-offs

- [Packed mode desyncs from latched flags] -> both written only in
  `voice_env_begin` (and the Off reset); single writer site.
- [Branch misprediction was not the cost; division overlap was] -> D3
  measures before/after on the real workload; stop-gate protects.
- [8 copies bloat the tick loop] -> D2 outlined default.

## Migration Plan

Revert of the spu.cpp/spu.h commit restores flag tests; `env_mode`
field removal is in the same commit. No save/state impact.
