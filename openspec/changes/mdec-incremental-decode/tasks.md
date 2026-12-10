# Tasks

## 1. Fast IDCT path

- [x] 1.1 Capture golden vectors from the current direct IDCT: add a test in `src/tests/test_base.cpp` decoding representative macroblocks (DC-only and mixed AC/DC, standard scale table) and hard-code the expected output words from the current implementation. Verify the new test passes against the unmodified decoder via `psx_test`.
- [x] 1.2 Implement `fast_idct_core` with `scalezag` pre-multiplication in run-length decode (`ps1_docs/cpu/mdec/macroblockdecodermdec.md`), selected only when the uploaded scale table equals the standard table (flag set at scale load); retain the direct matrix IDCT for non-standard tables. Verify golden outputs stay within ±1 per channel, the existing flat/white and scale-table tests pass unchanged, and `psx_test` is green.

## 2. Incremental, cycle-charged decode

- [x] 2.1 Rework command-1 completion into a cursor-based drain (`decode_cursor`, `input_complete`, cycle accumulator, `mdec_step` spending `MDEC_MB_CYCLES` per macroblock; macroblock attempts are all-or-nothing with cursor restore on insufficient data; busy clears and `status_low` settles only when the drain reaches end-of-input). Verify new tests: busy remains set after the last input word until enough cycles elapse, output becomes available incrementally while busy, and the final output bytes equal the golden whole-command decode.
- [x] 2.2 Wire the drain into both execution paths: an MDEC next-event deadline in the scheduled path (serviced before DMA at equal deadlines) and `mdec_step` per step in the precise path. Verify with `psx_test` (deadline/service behavior) and a headless run reaching the SotN title screen unchanged.

## 3. DMA-out gating

- [x] 3.1 Make MDEC-out DMA wait for decoded bytes: when the requested output is not yet decoded, defer channel completion through the DMA delay mechanism re-checking availability until the drain provides it, instead of transferring zeros. Verify with a DMA-out-started-while-busy test (completes only after decode, transfers the decoded pixels) and the existing `test_mdec_dma` checks.

## 4. Schema, full suite, manual verification

- [x] 4.1 Regenerate `src/platform/debug_state_schema.inc` with `tools/gen_debug_state.py` for the new `Mdec` fields; verify the diff is limited to those fields and run `cmake --build --preset x64-windows-rel` plus `ctest --test-dir out/build/x64-windows -R psx --output-on-failure` (22/22 expected, checking gated suites actually ran).
- [x] 4.2 Manual: play the SotN intro FMV and countryside scene in the windowed build; verify steadier frame cadence than before, colors unchanged (orange logo/sunset), and no audio or gameplay regressions. Record the result on the change before archiving. (Verified by the user in the windowed build: FMV cadence improved, colors and audio unchanged.)
