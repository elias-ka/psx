# Proposal

## Why

VRAM uploads store one halfword at a time through `copy_word`
(`src/emulator/gpu.cpp`): the wrapped index is recomputed per halfword,
the row-straddle hold is tested per halfword, and the masked/tagged
writer choice is re-derived per halfword, even though mask/tag policy is
fixed for the whole transfer at `begin_upload`. The archived GPU
host-path design planned an adjacent-pair u32 store that was never
implemented; its baseline put uploads at ~180 Mpx/s versus ~675 Mpx/s for
VRAM copy. Texture/sprite-heavy games upload every frame, so this is a
per-frame cost in exactly the workloads the rasterizer dominates.

## What Changes

- Latch mask-check/mask-set/tag policy at `begin_upload` and dispatch the
  upload loop on it once per transfer (bounded template variants).
- Add an adjacent-pair fast path: with no hold pending, inside the row,
  and unmasked/untagged, store a full u32 word per two halfwords.
- Keep masked, tagged, and odd-width hold paths on the existing
  per-halfword logic, unchanged.

Internal optimization, no guest-visible change; `skip_specs: true`.
Out of scope: VRAM readback shape beyond the same index hoist if trivial,
DMA feeding, display output.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- None. VRAM contents, mask/tag semantics, and upload wrapping unchanged.

## Impact

- Affected subsystem: emulator GPU (`src/emulator/gpu.cpp`), benchmark
  harness (`src/tools/benchmark.cpp`, existing `--path transfers`).
- Reference: `ps1_docs/gpu/vram.md` / GP0 upload behavior in
  `ps1_docs/gpu/index.md` (behavior unchanged).
- Verification: GPU golden-image suite (upload/readback cases),
  `ctest -R psx`, paired transfers bench, clean-build budget.
