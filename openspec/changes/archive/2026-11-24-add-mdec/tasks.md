# Tasks

## 1. Device skeleton and registers

- [x] 1.1 Add `src/v2/mdec.{h,cpp}` with the register window, status, control,
      command/parameter buffering, and reset. Verify `psx2_test` covers the
      reset status `80040000h`, the remaining-parameter count, and the reflected
      depth/signed/bit15 bits.
- [x] 1.2 Add the output FIFO read path and status bits 31 and 27. Verify a
      decode's first word is readable and the empty flag follows the last read.

## 2. Colored decode

- [x] 2.1 Implement commands 2 and 3 (quant and scale tables) and command 1's
      run-length block decode, dequantization, IDCT, and YUV-to-RGB into 15bpp
      and 24bpp output. Verify with a flat macroblock: one DC-only block per
      component, end-of-block markers, and a uniform 16x16 result.
- [x] 2.2 Verify the 24bpp and 15bpp output lengths (768 and 512 bytes per
      macroblock) and that `FE00h` padding between blocks is skipped.
- [x] 2.3 Add the MDEC device to the machine's bus registration and reset path.
      Verify the register window reads and writes without falling through to
      the dummy I/O block.

## 3. DMA channels

- [x] 3.1 Add channel ids 0 and 1 to `src/v2/dma.{h,cpp}` and implement MDECin
      and MDECout with the existing eager transfer and completion delay.
      Verify a channel-0 transfer feeds the command port in order and a
      channel-1 transfer writes the decoded words to RAM.
- [x] 3.2 Verify both channels set their completion flag and interrupt like
      the existing channels.

## 4. Integration and verification

- [x] 4.1 Run SotN's intro from the disc and confirm the FMV decodes into
      visible frames instead of stopping at a blank screen. Record the result.
- [x] 4.2 Build all targets and run
      `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`;
      confirm the existing suites still pass.
- [x] 4.3 Re-capture the cycle-mode SPU WAVs and compare SHA-256 with the
      previous baseline; MDEC must not disturb headless audio.

## Workflow follow-up

- Archive the change after the review requirements are satisfied.
