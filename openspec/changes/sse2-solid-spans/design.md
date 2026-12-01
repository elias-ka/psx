# Design

## Context

See `proposal.md` - Why. `write_span_untextured` already splits the common
flat/no-dither/no-semi/no-mask/no-tag case into a plain store walk. It used a
32-bit pair copy for the whole run.

## Decision

Use SSE2 `_mm_set1_epi16` and `_mm_storeu_si128` for eight pixels per store.
The destination is not required to be 16-byte aligned, so the unaligned store
is used. The tail handles four pixels with a 64-bit copy, two with a 32-bit
copy, and one with a scalar store. The SSE2 path is guarded by
`_M_X64 || __SSE2__`; other hosts keep the pair loop.

Alternatives rejected: a `memset` per span cannot produce a 16-bit color
pattern; AVX2 would require a runtime dispatch and gives no benefit once the
store is already sixteen bytes wide.

## Measured result

`psx_bench --path raster` on the reference machine:

| Case | Before | After |
| --- | ---: | ---: |
| Solid rectangle | 434.7 Mpx/s | 11,353.8 Mpx/s |

The 3,000-field Crash run stayed within host variance (1.85-1.96 ms/field),
because that workload's raster share is dominated by textured spans. The change
is kept for solid-heavy scenes and the raster benchmark.

## Risks / Trade-offs

- [Unaligned 16-byte stores cross a page] -> A span is at most 1024 pixels and
  the destination is within the VRAM backing; unaligned stores are valid.
- [Non-x86 host] -> The scalar tail remains and the build has no SSE2 include on
  that path.
- [Pixel mismatch] -> The GPU golden-image suite compares the rendered output.
