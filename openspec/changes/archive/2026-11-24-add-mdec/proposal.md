# Proposal

## Why

SotN now boots from its own disc, reaches its executable, and then sits on a
blank intro. The game is trying to play an FMV, but psx2 has no MDEC: reads and
writes at `1F801820h`/`1F801824h` fall through to the dummy I/O block, so the
compressed stream is never decoded. This blocks FMV intros in most games and any
title that decodes video or textures through the MDEC.

## What Changes

- Add an `emulator/mdec` device at `1F801820h`/`1F801824h`: command and
  parameter port, data-response port, status, and control/reset.
- Support the three commands games use: decode macroblock (1), set quant
  tables (2), and set scale table (3). Commands 0 and 4 through 7 are no-ops
  that still reflect their status bits.
- Decode colored macroblocks: run-length block decode, dequantization, IDCT,
  and YUV-to-RGB, in 24bpp and 15bpp, signed or unsigned, with the 15bpp
  bit-15 flag. Output is produced as 16x16 pixel macroblocks.
- Add DMA channels 0 (MDECin) and 1 (MDECout), gated by the control register's
  data-in and data-out enables.
- Reset restores the documented status value and aborts the current command,
  but keeps the quant and scale tables, as the hardware does.
- Add tests for the register/status contract, a flat macroblock decode, and
  both DMA directions.

Out of scope: the 4bpp and 8bpp monochrome/texture modes, bit-exact IDCT and
YUV rounding, MDEC cycle timing, malformed-stream recovery, CD audio, and FMV
streaming from the disc beyond the data the game already feeds.

## Capabilities

### New Capabilities

- `emulator/mdec`: the macroblock decoder's registers, commands, bitstream
  decode, and colored pixel output.

### Modified Capabilities

- `emulator/dma`: adds the MDEC-in and MDEC-out channels and their transfer
  rules.

## Impact

- `src/v2/mdec.h`, `src/v2/mdec.cpp` (new): device state, command/parameter
  handling, block decode, IDCT, color conversion, and the output FIFO.
- `src/v2/dma.{h,cpp}`: channel ids and the two MDEC transfer paths.
- `src/v2/machine.{h,cpp}`: register the device on the bus and own its buffers.
- `src/v2/test_base.cpp`: register/status, decode, and DMA tests.
- `src/v2/CMakeLists.txt`: the new source.
- Hardware reference: `ps1_docs/cpu/mdec/macroblockdecodermdec.md` and
  `ps1_docs/system/dmachannels.md`.

All device state and buffers are arena-owned; no exceptions, RTTI, or heap
allocation. The work does not touch the frozen v1 emulator.
