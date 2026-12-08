# Design

## Context

See `proposal.md`. Block loops in `src/emulator/dma.cpp`:
`dma_run_gpu_block` tests `to_device` per word (~323),
`dma_run_spu` tests `to_device` and loop-invariant `mode_ok` per word
(~516-523), `dma_run_mdec` tests `to_device` per word (~581);
`dma_run_cdrom` (~407-471) carries per-word budget logic. Direction is
decoded once in `dma_run_pending` (~599-630). Each loop body is small
(~30 lines); state is the existing `Dma` struct, no lifetime changes.

## Goals / Non-Goals

- Remove per-word direction/mode tests in the GPU, SPU, and MDEC loops
  via `if constexpr` policy variants dispatched once per transfer.
- Hoist the RAM-window check when a contiguity pre-check proves the
  whole walk in-window.
- Non-goals: register semantics, sync/interrupt timing, CD budget
  policy, beat/size handling.

## Decisions

### D1 - `<bool ToDevice>` (+ `<bool ModeOk>` for SPU) loop templates

Justified template deviation: <=2 instantiations per loop (4 SPU), each
removing 1-2 predictable branches/word and letting the compiler drop
the dead direction path (e.g. SPU reads never test `mode_ok`). Dispatch
sits at the existing decode site in `dma_run_pending`, so no decode
logic moves. Mirrors the `bus_read<Width>` and raster precedents.

### D2 - Profile first; CD-ROM loop only if word-bound

First task reads the DMA section share from `--path game --profile` and
a transfers micro-count. GPU/SPU/MDEC loops proceed on that evidence;
the CD-ROM loop joins only if its per-word direction branch is shown to
matter against its budget logic. If total DMA loop share is negligible
in profile, stop and record why (the change is still correct but not
worth the duplication).

### D3 - Measurement gate

Paired `--path game` runs are expected to bury sub-1% effects in host
noise, so acceptance is: (a) isolated transfers-path or loop-level
paired bench >=1.10x on GPU/SPU transfer cases, (b) game profile DMA
share not regressed, (c) `ctest -R psx` + GPU/DMA test ROMs pass,
(d) clean-build within 1.10x. No frame-rate claim is made.

## Rejected Alternatives

- Runtime branch hoist by splitting loops manually: duplicates bodies
  in source instead of instantiations; same code size, worse to maintain.
- Loop unswitching hints/`[[likely]]` on direction: unpredictable-layout
  fix for a value that is loop-invariant; template makes it structural.

## Measured Result — NOT LANDED (D2 stop-gate)

Crash Bandicoot (USA), `--path game --profile`, JIT on:

| Workload | dma share | Context |
| --- | ---: | --- |
| Title/attract, 3,000 fields | 0.0% (0 ms) | cpu 75.7%, spu 13.0%, sync 6.0% |
| Gameplay (scripted presses), 6,000 fields | 0.0% (0 ms) | cpu 82.9%, spu 8.6%; 35,333 JIT compiles confirms gameplay reached |

`dma_ns` wraps `machine_service_dma` in the scheduled loop
(`machine.cpp` ~937-943), so the attribution is valid in this mode: the
DMA block loops together cost under 0.1% of wall time in both workloads.
Removing one predictable branch per word from loops at that share cannot
produce a measurable frame gain, and no DMA-loop micro-bench exists to
claim a loop-local win against (the transfers bench drives GP0 directly,
not `dma_run_*`). Per D2 the change stops here; the template
specialization remains available if a future workload (e.g. FMV-heavy
or DMA-bound homebrew) shows a material DMA share.

## Risks / Trade-offs

- [Dead-path removal changes a subtle per-word side effect] -> bodies
  are copied, not rewritten; direction branches already select between
  the same two sub-bodies verbatim.
- [Gain below noise everywhere] -> D2/D3 stop-gates; worst case the
  profile data is recorded and loops stay generic.

## Migration Plan

Revert of the dma.cpp commit restores runtime tests; no state impact.
