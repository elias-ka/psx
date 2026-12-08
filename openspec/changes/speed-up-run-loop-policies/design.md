# Design

## Context

See `proposal.md`. `cpu_run_until` (`src/emulator/cpu.cpp` ~1768-1920)
re-tests `cache->enabled`, `cache->jit != nullptr && !cache->paranoid`
(twice), and `stats == nullptr` (twice) per block, and repeats
`bus_fetch_is_cacheable` after already probing it at entry.
`machine_service_due` (`src/emulator/machine.cpp` ~923-964) repeats
`machine->profile ? ... : 0` ~12 times per batch; `machine_deadlines`
re-tests `spu_clock` per slice, though `machine.h` (~148-151) guarantees
the clock is set before the first field. Policy values are genuinely
run-invariant. No `[[likely]]` exists anywhere in `src/emulator` today.

## Goals / Non-Goals

- Compile the invariant policy tests out of the per-block and per-batch
  entries via bounded policy templates dispatched once at entry.
- Add `[[likely]]` layout hints: bus page-hit (`bus.cpp` ~310, ~400),
  block-local flag (`cpu.cpp` ~1671), timer bulk path (`timers.cpp`
  ~247), empty DMA pending mask (`dma.cpp` ~605).
- Non-goals: precise `machine_step` templating (reference path),
  scheduler/deadline policy changes, JIT chaining internals.

## Decisions

### D1 - Policy templates `Stats × JIT × Profile × SpuClock`

`cpu_run_until` and `machine_run`/`machine_service_due` bodies become
`template<bool StatsOn, bool JitOn, bool ProfileOn, SpuClockMode>`
with `if constexpr` guards, dispatched once in the public entry points.
Justified template deviation: values are run-invariant (spu_clock is
set-once by contract), instantiation count <=8 small bodies, and the
duplicated cacheability probe is hoisted into the dispatch prologue.
Stats/profile accounting code paths are identical inside each variant.

### D2 - `[[likely]]` as a separate annotation-only commit

Four sites, zero semantic content, own commit so the paired bench can
attribute (or refute) its effect separately from D1. Expected gain is
icache layout only (~0.5-2%); it is bundled here because both changes
target the same "predictable branch paid per entry" cost class.

### D3 - Honest gate: land only on shown gain

Paired bench (`--path nocache` and `--path game`) with >=5 alternating
sessions. This change's own estimate is 1-3% interpreter, <1% JIT-on —
likely below the 1.10x floor alone. Pre-registered decision: if paired
medians do not separate beyond noise, do not land D1 (record numbers,
keep the hoisted duplicate-probe fix if it rides along cleanly);
`[[likely]]` may still land alone if its paired delta is positive.

## Rejected Alternatives

- Branch hints alone for the policy tests: `[[likely]]` does not remove
  the tests, and the duplicated probe remains.
- Caching policy in a struct read once per block: same tests, fewer
  times; template removes them and enables dead-code elimination.

## Measured Result — PARTIAL (annotations landed, templates dropped)

Paired Crash game runs (counterbalanced, NTSC BIOS):

| Change | JIT-off median | JIT-on median |
| --- | ---: | ---: |
| `[[likely]]` annotations (bus page/fetch, block-local, timer bulk, DMA-empty) | 1.034x (3 pairs) | 1.006x (3 pairs, noise) |
| `machine_service_due<ProfileOn>` template (experiment, reverted) | — | 1.025x median, ranges fully overlap (no separation) |

Per D3's pre-registered rule the machine template was dropped: median
positive but ranges overlap completely, so the effect is not shown.
The `cpu_run_until` template (task 2.1) was not attempted: duplicating
the hottest function ×4 carries the icache regression risk demonstrated
in the interpreter-memory investigation (force-inlined variants at
0.71-0.74x), against an expected <1% JIT-on gain. The duplicated
cacheability probe at `cpu.cpp` ~1896 was also left alone for the same
reason — it sits behind the hot-threshold check, not per block.

Landed: the annotation-only commit (`2f142b2`), positive on the
JIT-off path it targets and neutral JIT-on. PeterLemon 29/29, GPU
19/19, `ctest -R psx` 20/20 on the final tree. Clean-build timing
skipped per user direction.

## Risks / Trade-offs

- [Variant bodies diverge] -> one templated body, `if constexpr` only;
  stats/profile outputs verified identical on a debug run.
- [JIT chained blocks bypass the runner] -> expected gain near zero
  JIT-on; acceptance rests on nocache/interpreter paths (D3).
- [Code growth] -> <=8 bodies of the loop shells; clean-build budget.

## Migration Plan

Two commits (policy templates, annotations); either reverts independently.
