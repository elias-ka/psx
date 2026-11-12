# Proposal

## Why

The BIOS shell deadlocks in its deferred GPU command flusher before the SCE
logo phase. With SCPH-1001 the SONY wordmark and triangle freeze from roughly
six seconds onward: display-start flips drop to about one per second, the CPU
stays in the flusher wait loop at `0x80050E68`..`0x80050E90`, the shell's
queue indices remain at 42/43, and the GPU queue pointers remain at 563/323.
The flusher's GPUSTAT wait mask is observed as zero after its queued callback
runs, so the queue never advances and the SCE diamond and PlayStation logo are
never drawn. This blocks validating the boot animation end to end.

The affected v2 subsystem is the GPU command-submission path: GPUSTAT
ready/FIFO bits, DMA handshake behavior, and the CPU register state preserved
across the flusher callback. Display scanout, the frontend, and the frozen v1
emulator are out of scope.

## What Changes

- Trace the shell's deferred GPU command flusher (`0x80050DAC`), its ring
  queue at `0x800DDE98`, and its callback at `0x8007925C`. Record entry/exit
  registers, queue indices, GPUSTAT reads, and the callback target.
- Identify whether the missing behavior is:
  - GPUSTAT command-submission tracking (IDLE/WFEP/DREQ) rather than static
    ready bits,
  - DMA request/completion handshake behavior,
  - or CPU register preservation across the flusher's `jalr` callback.
- Implement the confirmed behavior so the flusher consumes its pending queue
  entry and the shell advances past the SONY logo phase.
- Add GPUSTAT command-submission state: bits 26 (IDLE), 28 (WFEP), and 25
  (DREQ) SHALL reflect queued command words and the configured GP1(04) DMA
  direction, and SHALL return to ready after the GPU consumes the last word.
- Once the SCE phase runs, validate the diamond: the Gouraud quad (`0x38`)
  split, winding, drawing offset, draw-area clipping, and color interpolation.
  Fix the rasterizer only if the captured frame proves a defect.
- If the trace proves the registers are lost in an exception, syscall, or
  thread switch, extend the change with an `emulator/cpu` delta and fix the
  preservation path there. (The trace ruled this out: the CPU correctly takes
  the pending interrupt. The loss is caused by a synchronous DMA IRQ3 that
  preempts the kernel before it reloads the interrupted registers.)
- Model DMA transfer duration: a completed transfer's channel flag and IRQ3
  request SHALL be delivered after the transfer's emulated duration, not
  within the instruction that starts it. This keeps a DMA started inside the
  VBlank callback from re-entering the exception handler before the kernel
  restores the interrupted flusher context.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/gpu`: GPUSTAT command-submission readiness (IDLE/WFEP/DREQ) now
  tracks queued command words and the configured DMA direction instead of
  asserting ready unconditionally.
- `emulator/dma`: DMA completion and its interrupt request now occur after the
  transfer's emulated duration instead of synchronously within the starting
  write.

## Impact

- `src/v2/gpu.h`, `src/v2/gpu.cpp`: command-submission state and GPUSTAT
  reporting.
- `src/v2/dma.h`, `src/v2/dma.cpp`, `src/v2/machine.cpp`: deferred DMA
  completion interrupt timing.
- `src/v2/cpu.cpp` was investigated and is not changed: the CPU correctly takes
  the pending interrupt; the missing behavior is the DMA completion timing.
- `openspec/specs/emulator/gpu/spec.md`: command-submission status delta.
- Hardware references: `ps1_docs/gpu/status-register.md`,
  `ps1_docs/gpu/i-o-ports-dma-channels-commands-vram.md`,
  `ps1_docs/gpu/drawing-timings.md`, and
  `ps1_docs/system/dmachannels.md`.
- Validation uses the headless SCPH-1001 boot, a VRAM dump of the SCE phase,
  and the existing test targets. No new hardware unit tests.
