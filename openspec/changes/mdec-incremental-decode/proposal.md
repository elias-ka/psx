# Proposal

## Why

PSX FMV playback (e.g. Castlevania: Symphony of the Night's Konami logo and opening movies) looks laggy/juddery in the windowed run beyond the content's inherent 15 fps. Our MDEC model concentrates all work into single guest fields: DMA transfers complete instantly and the whole decode command runs synchronously in the DMA/register callback (`finish_command`), with a naive 1024-multiply IDCT per block. That host-time burst can overrun the field it lands in, making frame durations uneven. Hardware decodes concurrently with guest execution, spreading the cost.

## What Changes

- MDEC decode becomes incremental and cycle-charged: after the last input word of a decode command arrives, the decoder drains macroblocks over subsequent guest cycles (deadline-scheduled like other devices) instead of decoding everything in the callback. Busy/status and FIFO-empty reporting reflect in-progress decoding, and output grows macroblock by macroblock.
- MDEC-out DMA completion is delayed until the requested output has been decoded (gated on decode progress), preserving today's correct image data for guests that start DMA-out while decoding is still in progress.
- The IDCT gets a fast path (the documented 80-multiplication `fast_idct_core` algorithm with its scale-zag pre-multiplication in run-length decode), used when the uploaded scale table is the standard one; the existing direct matrix IDCT remains for non-standard tables.
- Output bytes are unchanged: macroblocks still compose in input order with identical YUV-to-RGB conversion and channel order (fast path may differ by ±1 rounding on some pixels, as on reference implementations).

Out of scope: changing the encoded FMV frame rate (15 fps content stays 15 fps), presenter/vsync pacing, CD sector delivery timing, and YUV coefficients.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/mdec`: decode timing becomes observable — busy lasts for a cycle-charged duration after input completes, output becomes available incrementally, and DMA-out completion waits for decoded data. The scale-table requirement gains the standard-table fast-path behavior.

## Impact

- Affected subsystems: MDEC (`src/emulator/mdec.cpp/.h`), DMA MDEC-out channel timing (`src/emulator/dma.cpp`), and the machine scheduler deadlines (`src/emulator/machine.cpp`) in both precise and scheduled paths.
- Hardware reference: `ps1_docs/cpu/mdec/macroblockdecodermdec.md` (decode order, `fast_idct_core`/`scalezag`, status/FIFO semantics). No documented decode-rate figure exists there; the per-macroblock cycle charge is an emulator calibration (see design).
- Tests: extend `test_mdec_flat_macroblock`/`test_mdec_dma` patterns in `src/tests/test_base.cpp` (busy duration, incremental availability, output equivalence fast-vs-direct, DMA-out gating); verify with `psx_test`, full `ctest -R psx`, and a manual listen/view of SotN intro FMVs.
