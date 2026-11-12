# Tasks

## 1. Interrupt controller

- [x] 1.1 Create `src/v2/interrupts.h` and `src/v2/interrupts.cpp` with the `Interrupts` struct, reset, `interrupts_read`, `interrupts_write`, `interrupts_raise`, and `interrupts_update_cpu`; cite `ps1_docs/system/interrupts.md` near the acknowledge and `CAUSE.bit10` logic. Verify `psx2_base` builds.
- [x] 1.2 Add `interrupts.h` and `interrupts.cpp` to the `psx2_base` source list in `src/v2/CMakeLists.txt`. Verify `cmake --build --preset x64-windows-rel --target psx2_base` succeeds.
- [x] 1.3 Add an `Interrupts` member to `Machine`, register `0x1F801070` (size 8) before the `0x1F801000` fallback, reset it with the machine, and call `interrupts_update_cpu` after each `cpu_step`. Verify `cmake --build --preset x64-windows-rel --target psx2 psx2_test` and `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` pass.
- [x] 1.4 Verify the interrupt state through the headless BIOS: run `psx2 --headless roms/SCPH1001.BIN` and sample `I_STAT`, `I_MASK`, and COP0 `CAUSE` after the boot reaches `ResetCallback`. Confirm `I_MASK` retains the kernel's `0x0009`, `I_STAT` is zero, and `CAUSE.bit10` is clear.

## 2. DMA register file and control semantics

- [x] 2.1 Create `src/v2/dma.h` and `src/v2/dma.cpp` with the `DmaChannel` and `Dma` structs, reset, channel register read/write, `DPCR` enable checks, and `DICR` flag/acknowledge/master-flag helpers; cite `ps1_docs/system/dmachannels.md`. Verify `psx2_base` builds.
- [x] 2.2 Add `dma.h` and `dma.cpp` to the `psx2_base` source list. Verify `cmake --build --preset x64-windows-rel --target psx2_base` succeeds.
- [x] 2.3 Add a `Dma` member to `Machine`, register `0x1F801080` (size `0x80`) before the fallback, reset it with the machine, and remove the now-dead GPUSTAT bytes from `machine_io_defaults`. Verify `psx2` and `psx2_test` build and `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` passes.
- [x] 2.4 Verify documented reset and `DICR` acknowledge behavior through the headless BIOS: sample `DPCR`, `DICR`, and `D6_CHCR` after the shell has written its DMA registers. Confirm `DPCR` reads `0x0F6F4321` (the documented reset `0x07654321` with DMA4 and DMA6 enabled by the shell's read-modify-write), `D6_CHCR` reads `0x11000002`, and `DICR` reads `0x00840000` (channel-2 flag cleared by the write-one acknowledge) rather than the raw written `0x04840000`.

## 3. OTC transfers

- [x] 3.1 Implement channel 6 OTC transfers in `dma.cpp`: 24-bit downward address walk, `BCR = 0` as `0x10000`, `0xFFFFFF` terminator, `CHCR` completion, and the documented OTC readback mask; cite `ps1_docs/system/dmachannels.md` and the OTC test source. Verify `psx2` builds.
- [x] 3.2 Connect OTC completion to `DICR` flag setting, master-flag recomputation, IRQ3 request, and the bus-error flag when a write targets non-RAM. Verify `psx2` builds and the existing `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` suite still passes.
- [x] 3.3 Verify the BIOS no longer spins on DMA6: run `psx2 --headless roms/SCPH1001.BIN` for at least 20 seconds, sample the emulated PC, and confirm it is outside the OTC poll loop `0x80050290..0x800502C4`. The transfer now completes (`D6_CHCR=0x00000002`), the BIOS prints `VSync: timeout (1:0)`, and the new wait is the shell's VSync timeout path at `0x800510D0..0x80051120`.

## 4. GPU DMA channels

- [x] 4.1 Implement channel 2 linked-list transfers: header parsing, payload forwarding to GP0 at `0x1F801810`, end marker handling, `MADR = 0x00FFFFFF` on completion, `CHCR` start clearing, and the malformed-list budget; cite `ps1_docs/system/dmachannels.md`. Verify `psx2` builds.
- [x] 4.2 Implement channel 2 block transfers for the RAM-to-device direction, including block-size/block-count zero handling and address stepping; cite the same DMA page. Verify `cmake --build --preset x64-windows-rel --target psx2_test_gpu` and `psx2_test_gpu --manifest roms/tests/gpu_tests.txt` still pass.
- [x] 4.3 Route GPU channel completion through the shared `DICR` flag/IRQ3 helper and verify the BIOS progresses past the GPU DMA path: run `psx2 --headless roms/SCPH1001.BIN` for at least 20 seconds and confirm the sampled PC is no longer in the shell's DMA poll loop. The GPU channel completes (`D2_CHCR=0x00000201`), the BIOS repeatedly prints `VSync: timeout (1:0)`, and the sampled PC is in the kernel/VSync timeout path (`0x000005C4..0x000005E0` and `0xBFC0D8E0..0xBFC0D8E8`).

## 5. Integration verification

- [x] 5.1 Run the full v2 build and test set: `cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_cpu psx2_test_peterlemon psx2_test_gpu`, then `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`. Confirm all pass.
- [x] 5.2 Run the headless BIOS for at least 30 seconds and compare the TTY log with the pre-change log. The `ResetCallback: _96_remove ..` line is still reached; the log then repeats `VSync: timeout (1:0)`. The sampled PC is in the kernel/VSync timeout path (`0x000005C4..0x000005E0`, `0x000000A8`, and `0xBFC0D8E0..0xBFC0D8E8`), and `D2_CHCR=0x00000201`. The next hardware wait is VBlank/IRQ0, not CD-ROM.
- [x] 5.3 Compare the observed behavior with the design's timing and bus-error assumptions. Updated `design.md` to record the GPU device-to-RAM GPUREAD behavior, the added payload-word budget, and the observed VSync/IRQ0 next wait.

## Workflow follow-up

- Archive the change after the BIOS-progress checkpoint is reviewed and the project's review requirements are satisfied.
