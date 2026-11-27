# Tasks

## 1. Timers

- [x] 1.1 Add the batched fast path to `timers_step`, keeping the per-tick walk for compare, overflow, and multi-wrap windows (`src/emulator/timers.cpp`)
- [x] 1.2 Cite `ps1_docs/system/timers.md` at the fast path and record why each fallback case exists

## 2. Texture filter

- [x] 2.1 Default `bilinear_filter` to off and document the choice next to the field (`src/platform/options.h`)
- [x] 2.2 Reorder the `--filter` help text so nearest is shown as the default (`src/platform/options.cpp`)

## 3. Verification

- [x] 3.1 Build `psx`, `psx_bench`, and the test binaries with the Windows release preset
- [x] 3.2 `ctest -R psx` — 18/18 pass
- [x] 3.3 PeterLemon CPU manifest — 29/29 pass
- [x] 3.4 Prove timer exactness: the field-6000 pixel-tag dump is byte-identical before and after
- [x] 3.5 Measure throughput on the same field range: 72.5 -> 95.6 fields/s
- [x] 3.6 Re-profile the new build and record the new hot list in `design.md`

## 4. Wrap-up

- [x] 4.1 Record the rejected alternatives (larger batch interval, presentation-stage filtering) in `design.md`
- [x] 4.2 Commit the timer change and the filter-default change separately

## Follow-ups (separate changes)

- SOTN reports a black screen and a hang when the intro is skipped with X while
  loading into the game. Reproducing it needs input, so it is blocked on a way
  to drive the pad from the CLI and belongs in its own change.
- Smoothing at window resolution needs a presentation shader; the GPU-API
  decision that would enable it is still open.
