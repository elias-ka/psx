# Proposal

## Why

The DMA block loops re-test transfer-invariant conditions per word:
`to_device` in the GPU, CD-ROM, SPU, and MDEC loops, plus `mode_ok` per
word in the SPU loop (`src/emulator/dma.cpp`). Direction and mode are
decoded once per transfer in `dma_run_pending` but not propagated into
the loops, and MSVC does not clone these bodies on its own. Transfers run
in every game (display lists, sectors, uploads), so a per-word branch
removed here is removed at maximum frequency, albeit at small individual
weight.

## What Changes

- Templatize the GPU, SPU, and MDEC block loops on `bool ToDevice`
  (SPU additionally on `bool ModeOk`); dispatch once from
  `dma_run_pending` where the values are already decoded.
- Hoist the per-word RAM-window re-check behind a contiguity pre-check
  where the walk provably stays in-window for the whole transfer.
- CD-ROM loop keeps its per-word budget logic; only its direction branch
  is specialized if the profile task shows it is word-bound.

Internal optimization, no guest-visible change; `skip_specs: true`.
Out of scope: DMA register semantics, sync modes, interrupt timing.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- None. Transfer contents, ordering, and completion interrupts unchanged.

## Impact

- Affected subsystem: emulator DMA (`src/emulator/dma.cpp`).
- Reference: `ps1_docs/system/dma.md` (behavior unchanged).
- Verification: DMA scenarios in game/test-ROM runs, `ctest -R psx`,
  `--path game --profile` DMA share before/after.
