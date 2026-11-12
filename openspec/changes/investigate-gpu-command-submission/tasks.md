# Tasks

## 1. Trace the flusher deadlock

- [x] 1.1 Add a temporary diagnostic that records the shell flusher entry at `0x80050DAC`, the ring indices at `0x80079298`/`0x8007929C`, the busy flag at `0x800792C4`, GPUSTAT reads, the callback pointer at `0x8007925C`, and `s0`..`s3` before and after the `jalr`; run `psx2 --headless roms/SCPH1001.BIN` for at least 15 seconds and save the trace. Verify the trace shows the first wait-loop entry, the submit path, and the register state after the callback.
- [x] 1.2 Decode the ring entry and classify the failure: identify the callback target, whether it executes a syscall or enters `0x80000080`, and whether it preserves `s0`..`s3`; document the ring stride and the meaning of `0x800DEA5C`/`0x80079D9C`. Verify the classification against the trace and the disassembly at `0x80050DAC`..`0x80050F88`.
- [x] 1.3 Record the classification in `design.md` and select the fix path. The trace showed a synchronous DMA IRQ3 preempting the kernel's context restore, so the proposal and specs gained an `emulator/dma` delta instead of a CPU delta. Verify the decision and artifacts agree.

## 2. GPU command-submission behavior

- [x] 2.1 Add pending-command state to `Gpu` and report GPUSTAT bits 26 (IDLE) and 28 (WFEP) from it, returning both to ready after the final queued word. The status trace showed `5680260a` while a packet was accepted, `4080260a` while parameters were pending, and `1680260a`/`5680260a` on the transition back to ready.
- [x] 2.2 Derive GPUSTAT bit 25 (DREQ) from the `GP1(04)` direction and the FIFO/RFFL state. Verified in the headless trace: direction 0 reports DREQ=0, direction 2 follows WFEP, and DREQ toggles with pending command words.
- [x] 2.3 Model DMA completion timing in `dma.h`/`dma.cpp`/`machine.cpp`: defer the IRQ3 request by the transfer's emulated duration (word count plus fixed overhead) while keeping the `DICR` flag update at completion. Verify the flusher trace shows the interrupt delivered after the kernel restores the interrupted context, the ring indices move past 42/43, and the busy flag returns to zero. The trace now reaches ring index 63 with no zeroed return; the visible SCE phase is still blocked by the shell's frame/phase loop (see 3.1).
- [x] 2.4 Remove the temporary diagnostics and verify `git diff` contains no logging left in `src/v2`. The `PSX2_TRACE_FLUSHER`/`PSX2_TRACE_GPU_STATUS` paths and their includes are gone; `git diff -- src/v2` adds no logging.

## 3. Boot and diamond verification

- [ ] 3.1 Run `psx2 --headless roms/SCPH1001.BIN` for at least 30 seconds and confirm display-start flips resume near 60 per second and the shell reaches the SCE logo phase; capture the visible VRAM rectangle. Verify the PC is no longer confined to `0x80050E68`..`0x800513C8` and the SCE frame is present.
- [ ] 3.2 Compare the captured SCE diamond with a reference frame and check the `0x38` Gouraud quad path: triangle split, winding, drawing offset, draw-area clipping, and color interpolation. Fix the rasterizer only if the capture proves a shape or color defect, then re-capture. Verify the diamond widens to a middle and narrows again, with its notch present.

Blocked: 3.1 and 3.2 need the shell to leave its VSync/phase wait at `0x80059DA4`..`0x80059E10`. After the DMA timing fix that loop runs at ~50 Hz with the display start pinned at 241 and both VRAM buffers still holding the SONY logo, so the SCE phase is never submitted. The remaining wait is in kernel event/timer or CD-ROM shell behavior, outside this change's GPU/DMA scope; track it in a separate change.
- [x] 3.3 Run the full build and test set: `cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_cpu psx2_test_peterlemon psx2_test_gpu`, then `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`, and `psx2_test_gpu --manifest roms/tests/gpu_tests.txt`. All passed: 4/4 ctest, 29/29 PeterLemon, 18/18 GPU.

## Workflow follow-up

- Archive the change after the boot-logo transition is reviewed and the project's review requirements are satisfied.
- If an `emulator/dma` delta was added during the trace, confirm it is synced before archiving.
