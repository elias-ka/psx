# Proposal

## Why

The retail BIOS now gets through VBlank and reaches a new hardware wait: it
issues `GP0(0xC0)` for a 16x1 VRAM read at `(704, 468)` and spins on GPUSTAT
bit 27 (RFFL). v2 decodes the command and consumes its parameters, but the
readback case is deferred, so RFFL never sets and the shell never receives the
data.

This is the immediate next BIOS dependency. Implementing the GP0 VRAM-to-CPU
read path also makes the already-wired DMA2 device-to-RAM path functional.

## What Changes

- Implement `GP0(0xC0)` VRAM-to-CPU readback:
  - Parse source X/Y and width/height using the same masking and zero-as-maximum
    rules as the other VRAM transfers.
  - Read two VRAM halfwords per 32-bit GPUREAD, low halfword first.
  - Wrap source coordinates at the VRAM edges.
  - Add a padding halfword when the transfer contains an odd number of pixels.
- Add the read/status side of the command:
  - Set GPUSTAT bit 27 (RFFL) after the command parameters are received.
  - Clear RFFL and restore GPUSTAT bit 26 (IDLE) after all words are read.
  - Reset or abort a pending read on GP1(00) / GP1(01).
- Keep the GP0 command decoder's existing two-parameter handling for `0xC0`.
- Validate with the BIOS's 16x1 read and the JaCzekanski `vramGet` helper as a
  reference.

Explicitly out of scope:

- Display scanout and the frontend view.
- 24bpp VRAM reads and 2MB VRAM.
- GPU write FIFO timing and busy-bit modeling for ordinary commands.
- DMA readback acceptance criteria; DMA2 direction 0 already reads GP0 through
  the same port, but it is not required for this change's BIOS checkpoint.
- CD-ROM, SIO0, SPU, MDEC, and GTE work.

## Capabilities

### New Capabilities

<!-- None. The GPU capability owns VRAM transfer commands and GPUSTAT. -->

### Modified Capabilities

- `emulator/gpu`: adds VRAM-to-CPU readback, GPUREAD data ordering, RFFL/IDLE
  status behavior, odd-halfword padding, and reset/abort semantics.

## Impact

- `src/v2/gpu.h`, `src/v2/gpu.cpp`: read FIFO state, `0xC0` finalize path,
  GPUREAD data generation, and RFFL/IDLE status updates.
- `src/v2/interrupts.h`, `src/v2/machine.cpp`: no required changes; the
  existing bus/MMIO dispatch already routes GP0 reads to the GPU.
- `openspec/specs/emulator/gpu/spec.md`: delta with the new readback
  requirements.
- Validation uses the retail BIOS (`psx2 --headless roms/SCPH1001.BIN`) and the
  existing GPU test suite. The JaCzekanski `vramGet`/mask-bit tests remain a
  behavioral reference.

Hardware references: `ps1_docs/gpu/memory-transfer-commands.md`,
`ps1_docs/gpu/status-register.md`,
`ps1_docs/gpu/i-o-ports-dma-channels-commands-vram.md`, and
`ps1_docs/system/dmachannels.md` for the DMA2 read path.
