# Proposal

## Why

The v2 BIOS boot now reaches the retail shell and stalls in its first GPU
ordering-table transfer. The shell writes `D6_CHCR = 0x11000002`, waits for the
OTC transfer to finish, and spins forever because v2 has no DMA controller.
The kernel has already unmasked VBlank (`IRQ0`) and DMA (`IRQ3`) in `I_MASK`
and enabled interrupts in COP0 `SR`, but no hardware line ever drives
`CAUSE.bit10`.

This is the first hardware dependency after the kernel and shell start running.
Without DMA and interrupt delivery, the shell cannot build its ordering table,
draw the boot screen, or reach the CD-ROM initialization that produces the next
BIOS log line.

## What Changes

- Add a DMA controller for the seven CPU-side DMA channels:
  - `D*_MADR`, `D*_BCR`, and `D*_CHCR` register storage and documented masks.
  - `DPCR` (reset `0x07654321`) with per-channel master enable.
  - `DICR` with write-1-to-clear channel flags, bus-error flag, master flag
    recomputation, and `IRQ3` on the master flag's 0-to-1 transition.
- Implement DMA channel 6 (OTC) reverse-clear transfers, including the
  documented `BCR = 0` maximum size and `CHCR` readback behavior.
- Implement DMA channel 2 (GPU) linked-list transfers and block/VRAM transfers
  so the shell can submit its ordering table and upload image data to GP0.
- Add the interrupt controller:
  - `I_STAT` at `0x1F801070` with edge-set status and write-0 acknowledge.
  - `I_MASK` at `0x1F801074`.
  - Drive COP0 `CAUSE.bit10` from `(I_STAT & I_MASK) != 0` without disturbing the
    software interrupt bits.
- Wire both devices into `Machine`, register their MMIO regions ahead of the
  existing I/O fallback, and restore documented power-on values on reset.
- Validate against the retail BIOS boot log and the existing CPU/GPU suites.

Explicitly out of scope:

- CD-ROM, timers, VBlank generation, SIO0, SPU, and MDEC.
- DMA channels 0, 1, 3, 4, and 5.
- Chopping, cycle-accurate DMA timing, CPU stalls, and the deferred write queue.
- GPU FIFO timing and GPUSTAT scanout/field bits.

## Capabilities

### New Capabilities

- `emulator/dma`: CPU-side DMA channel registers, `DPCR`/`DICR` semantics, the
  OTC reverse-clear transfer, and GPU command-list and block transfers.
- `emulator/interrupts`: `I_STAT`/`I_MASK` aggregation and the CPU interrupt
  line (`CAUSE.bit10`) driven by device interrupt sources.

### Modified Capabilities

<!-- No existing capability requirements change. The machine already owns device
     state and reset; the bus already dispatches MMIO; the CPU already takes
     interrupts; the GPU already reports DMA-ready status. -->

## Impact

- New `src/v2/dma.h`, `src/v2/dma.cpp`, `src/v2/interrupts.h`, and
  `src/v2/interrupts.cpp`; updated `src/v2/machine.h`, `src/v2/machine.cpp`, and
  `src/v2/CMakeLists.txt`.
- `Machine` gains DMA and interrupt state and registers their MMIO regions before
  the existing `0x1F801000` fallback so the fallback no longer absorbs them.
- `Machine` reset initializes DMA registers, `DPCR`, `DICR`, `I_STAT`, and
  `I_MASK` to documented power-on values.
- The existing `io_regs` fallback keeps handling memory-control, SIO, CD-ROM,
  SPU, and other unimplemented ports.
- Validation depends on the retail BIOS boot log (`psx2 --headless
  roms/SCPH1001.BIN`) and regression of `psx2_test`, `psx2_test_peterlemon`, and
  `psx2_test_gpu`. The JaCzekanski DMA tests remain a reference but are not built
  in this repository.

Hardware references: `ps1_docs/system/dmachannels.md`,
`ps1_docs/system/interrupts.md`, `ps1_docs/system/iomap.md`,
`ps1_docs/gpu/status-register.md`, and
`ps1_docs/kernelbios/cdrom-functions.md` for the `_96_remove` boot trace.
