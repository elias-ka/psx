# Design

## Context

See `proposal.md`. `copy_word` (`src/emulator/gpu.cpp` ~406-454) runs per
halfword: computes the wrapped VRAM index via `(y&511)*1024+(x&1023)`,
tests the row-straddle hold, flushes the hold, and re-derives
masked/tagged writer selection. Policy (`mask_check`, `mask_set`,
tagged destination) is latched for the whole transfer in
`begin_upload` (~387-404). The archived host-path design recorded
~180 Mpx/s upload vs ~675 Mpx/s VRAM copy and planned a pair store that
was not implemented. Console state only; no new allocation or lifetimes.

## Goals / Non-Goals

- Store adjacent halfword pairs as one u32 in the common unmasked,
  untagged, in-row case; hoist invariant policy out of the per-halfword path.
- Bit-identical VRAM contents in all cases, including odd widths and
  row straddles.
- Non-goals: DMA feed rate, readback rewrite, display path, GPU command
  dispatch.

## Decisions

### D1 - Pair store as the primary win; policy template secondary

The mechanism is algorithmic, not template magic: when no hold is
pending, `cx+1 < width`, and policy is unmasked/untagged, the two
halfwords of a GP0 word are adjacent VRAM cells, so one `mem_copy` of
the full word replaces two indexed halfword stores and index
recomputations. Template variants `copy_word_t<MaskCheck, MaskSet,
Tagged>` (<=8, realistically 2 hot) only remove the policy re-derivation;
the held/masked/tagged paths keep today's logic verbatim. This
combination is the justified template deviation: bounded, per-transfer
dispatch, one body per policy.

### D2 - Hold and wrap semantics stay exactly as-is

The hold mechanism (pending halfword at row end / odd positions) and
x/y wrapping (`&1023`/`&511`) are preserved operation-for-operation in
the slow path. The pair path is taken only when its preconditions prove
no hold interaction (no pending hold, pair does not cross the row end).

### D3 - Measurement gate

Re-baseline first: `--path transfers` exists but its numbers predate the
cursor change. Record upload Mpx/s before, then paired alternating
sessions after; floor >=1.10x median on upload, VRAM copy/fill cases
within noise, clean-build within 1.10x. GPU golden suite covers
upload/readback/mask cases.

## Rejected Alternatives

- Template-only (no pair store): removes predictable branches but keeps
  per-halfword stores; the archived profile gap is store/index bound.
- Batch whole rows into a staging buffer: new lifetime/copy complexity
  for the same stores the pair path already halves.

## Measured Result

Baseline (pre-change): 1 MB upload 273.8 Mpx/s, direct GP0 upload
267.8 Mpx/s (vs 18,440 Mpx/s disjoint copy — gate passed by a wide
margin). Counterbalanced paired sessions (6 pairs, `--path transfers`),
medians:

| Case | Baseline | Candidate | Ratio |
| --- | ---: | ---: | ---: |
| 1 MB upload | 274.7 | 408.9 | 1.489 |
| direct GP0 upload | 267.4 | 416.4 | 1.558 |
| vram readback | 424.9 | 457.5 | 1.077 |

Upload ranges are fully disjoint. Transfer check lines (copy/mask
checks, checksum `80b40000`, straddle/flush, gpustat) are byte-identical
between baseline and candidate. Implementation note: the pair store
landed with the mask policy hoisted once per word (D1's secondary item)
instead of `copy_word_t` instantiations — the template variants were
assessed unnecessary since the pair store is the win; tagged pairs store
the tag pattern too. GPU suite 19/19, `ctest -R psx` 20/20. Clean-build
timing (final run of that measurement): candidate median 41.7 s vs
baseline 38.2 s = 1.09x, within budget.

## Risks / Trade-offs

- [Pair path fires across a wrap/hold boundary] -> preconditions in D2;
  golden upload cases include odd widths and edge wraps.
- [Per-word GP0 call overhead caps the gain] -> D3 measures end-to-end
  via `raster_draw`/transfers bench, not the inner loop alone; stop if
  the floor is not met.

## Migration Plan

Revert of the gpu.cpp commit restores per-halfword uploads; no state or
save-format impact.
