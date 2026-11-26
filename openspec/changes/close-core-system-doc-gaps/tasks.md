# Tasks

## 1. I/O map and SIO1

- [x] 1.1 Split the serial block in `machine_io_read/write`: SIO0 ends at
  `1F80104Fh`, SIO1 starts at `1F801050h`. Build `psx2` and verify with a
  PS-EXE probe that SIO0 pad and card transfers still work and that SIO1
  offsets no longer land in SIO0.
- [x] 1.2 Add `src/v2/sio1.h` and `src/v2/sio1.cpp` with DR, SR, MR, CR, the
  internal register at `1F80105Ch`, and BR; reset them from `machine_create`
  and `machine_reset`. Verify a probe reads SR (`TXRDY|TXU|CTS` set, RXRDY
  clear), round-trips MR/CR/BR, and sees a DR write complete without an error.
- [x] 1.3 Request interrupt source 8 for TXIEN while the transmitter is ready,
  clear it on CR bit 4 or bit 6, and never request it from the receiver.
  Verify `I_STAT` bit 8 with a probe and that acknowledging it re-arms.
- [x] 1.4 Re-run the BIOS boot and a pad/card title and verify SIO0 behavior is
  unchanged (`psx2_test_peterlemon` and the SIO0 probe). Rebase on
  `complete-sio0-pad-card`, which edits `sio0.*` and the IRQ7 path.

## 2. Memory control and the memory map

- [x] 2.1 Seed the documented memory-control defaults in
  `machine_seed_io_regs` (`DEV0_ADDR`, `DEV8_ADDR`, the six Delay/Size
  registers, `COM_DELAY`, `DRAM_CTRL`). Verify reads after create and after
  reset with `psx2_dbg` or a probe.
- [x] 2.2 Apply `DEV2` size bits 16-20 to the BIOS window: N >= 22 enables the
  mirrored 4 MiB window, anything else keeps 512 KiB. Verify `1FF00000h`
  returns the `1FC00000h` byte with size 22 and faults with size 19, and that
  the field reads back.
- [x] 2.3 Mask Delay/Size bit 30 on read for `1F801008h..1F80101Ch`; verify
  writing `FFFFFFFFh` reads back with bit 30 clear and the other bits set.
- [x] 2.4 Add the locked-range table from `unpredictablethings.md` to the I/O
  handler and set `bus.fault` on a hit; keep `1F8010F8h..1F8010FFh` ignored.
  Verify a read at `1F801140h` and a write at `1F801078h` report a bus error,
  `1F801070h`/`1F801100h` still work, then run the boot/game set; if a title
  regresses, keep the offending range tolerant and record the exact range.

## 3. Interrupts

- [x] 3.1 Remove the device-driven `interrupts_clear` calls from
  `sync_gpu_irq` and `sync_cdrom_irq`; keep `irq_line` for edge detection and
  keep the CD-ROM re-latch in `machine_interrupts_write`. Rebase on
  `complete-cdrom` and `fix-vblank-event-dispatch`, which also edit
  `machine.cpp`.
- [x] 3.2 Verify with a probe that `I_STAT` bit 1 and bit 2 stay set after the
  device flag drops and clear only on a software acknowledge, that a second
  rising edge raises them again, and that the CPU does not take an interrupt
  storm during the BIOS boot.
- [x] 3.3 Verify `GP1(02h)` clears `GPUSTAT` bit 24 and the GPU's own request
  only: a probe issues `GP0(1Fh)`, reads `I_STAT` bit 1, issues `GP1(02h)`,
  and still reads bit 1 set until it acknowledges.

## 4. DMA channels

- [x] 4.1 Store all 32 bits of `DPCR` (drop the `& 0x7FFFFFFF` mask). Verify a
  write of `AABBCCDDh` reads back unchanged and reset still gives `07654321h`.
- [x] 4.2 Normalize the channel register offset so `1F8010x8h` and
  `1F8010xCh` address the same `CHCR` for channels 0-5, in reads and writes.
  Verify a start written through `1F8010ACh` runs the GPU channel and both
  addresses read back the same value.
- [x] 4.3 Apply the sync-mode rules: SyncMode 0 leaves `MADR` and `BCR` as
  written (CD-ROM and SPU runners stop writing `MADR` back), SyncMode 1
  consumes `BCR` bits 16-31, SyncMode 2 keeps the node walk. Update the
  existing CD-ROM DMA test's `MADR` expectation to the written address and add
  probe checks for D2/D3/D4 in both modes.
- [x] 4.4 Re-run the MDEC, CD-ROM, GPU, and SPU DMA checks plus the boot set;
  verify a CD read still reaches the guest and a VRAM readback still matches.

## 5. Timers

- [x] 5.1 Set `INTF` to one on a mode write; keep it one in pulse mode except
  during the request; invert it per request in toggle mode and request on the
  one-to-zero edge; leave it zero after a one-shot toggle request. Verify with a
  probe: pulse readback, first-compare toggle request, one-shot suppression,
  and repeat-mode every-second-request.
- [x] 5.2 Add `vblank_count` to `Gpu` at the vblank edge, pass hblank and
  vblank deltas into `timers_step`, and implement `GATM` 1 and 3 for timers 0
  and 1 plus the Timer 2 stop/free-run modes. Verify with a probe that a
  `GATM=1` timer reloads at the edge, `GATM=3` waits for the first edge, and
  Timer 2 holds or counts as selected.
- [x] 5.3 Re-run the BIOS intro and the timer waits; verify the shell still
  reaches the same phase, and record any change in `verification.md`.

## 6. Regression and records

- [x] 6.1 Build `psx2`, `psx2_dbg`, `psx2_test`, `psx2_test_cpu`, and
  `psx2_test_peterlemon`; verify `ctest --test-dir out/build/x64-windows -R
  psx2 --output-on-failure` passes.
- [x] 6.2 Run `psx2_test_peterlemon --manifest
  roms/tests/peterlemon_cpu_tests.txt`; verify every case passes.
- [x] 6.3 Boot the retail BIOS and at least one disc title plus one pad/card
  title; record the exact commands and observed result in
  `openspec/changes/close-core-system-doc-gaps/verification.md`.
- [x] 6.4 Confirm `openspec validate close-core-system-doc-gaps --strict`
  passes and that the four modified/new capability specs match the implemented
  behavior before archiving.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Sync the `emulator/bus`, `emulator/dma`, `emulator/timers`, and new
  `emulator/sio1` specs during archive.
