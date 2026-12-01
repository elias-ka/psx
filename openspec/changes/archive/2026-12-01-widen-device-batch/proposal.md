# Proposal

## Why

The scheduled device fan-out is still one of the largest non-raster costs in a
frame. On the documented Crash workload, 256-cycle batches produced roughly
9.2 million slow-device services over 3,000 fields, and the scheduler/sync
share was about 18-20% of attributed wall time. The services are short but the
call frequency, deadline re-arm, and interrupt sync are paid every 256 cycles.

A 768-cycle batch is one SPU sample and about one third of an NTSC scanline.
It cuts the service count by three without changing any device total and keeps
timer interrupt latency under one scanline.

## What Changes

- `MACHINE_DEVICE_BATCH_CYCLES` grows from 256 to 768.
- The machine spec's slow-device batch bound and timer interrupt latency bound
  move from 256 to 768 cycles.
- The GPU scanline, SPU sample, DMA completion, and run-budget deadlines keep
  their existing precision and still bound a run independently.

Out of scope: GPU/raster, SPU, DMA, timer state machines, cycle accuracy beyond
the documented high-level model, and any guest-visible timing change beyond the
wider batch granularity.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- `emulator/machine`: the slow-device batch bound and timer interrupt latency
  bound change from 256 to 768 cycles.

## Impact

- `src/emulator/machine.h`: the batch constant.
- `openspec/specs/emulator/machine/spec.md`: the batch and latency bounds.
- `src/tests/test_base.cpp`: any test that asserts the old batch bound.
- Benchmarks: the documented Crash 3,000-field run and `ctest -R psx`.
