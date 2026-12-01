# Design

## Context

See `proposal.md` - Why. The scheduled machine services the timers, SIO0,
SIO1, and CD-ROM on a fixed batch boundary; the GPU, SPU, and DMA keep their
own deadlines. The batch was widened from 32 to 256 cycles by the frame
throughput change. The remaining cost is service frequency rather than the
individual handlers.

## Decision

Set `MACHINE_DEVICE_BATCH_CYCLES` to 768.

At 33.8688 MHz, 768 cycles is 22.7 us, one SPU sample, and about one third of
an NTSC scanline (2152.5 cycles). The GPU scanline, SPU sample, DMA completion,
and run-budget deadlines still bound a run independently, so the slow devices
cannot run past their own deadline by more than the ordinary block overshoot.

Alternatives:

- 512 cycles: a smaller cut in service count with a smaller latency bound; the
  paired runs did not show a clear additional benefit over 768.
- 1024 or 2048 cycles: timer interrupt latency exceeds a scanline and a
  polling loop can observe up to 30-60 us of timer staleness; rejected.
- Per-device batch intervals: more complex and unnecessary for this gain.

## Measured result

Crash Bandicoot (USA), 3,000 fields, scripted input, alternating binaries on
the same host:

| Run | 256-cycle batch | 768-cycle batch | Ratio |
| --- | ---: | ---: | ---: |
| 1 | 2.06 ms/field | 1.90 ms/field | 1.08x |
| 2 | 1.95 ms/field | 1.80 ms/field | 1.08x |

The improvement is concentrated in the boot/loading bucket (about 0.97 ms
versus 1.08-1.27 ms per field); the gameplay bucket is unchanged because the
rasterizer and CPU dominate it.

## Risks / Trade-offs

- [Timer interrupt latency grows] -> The bound is 768 cycles, still under one
  scanline; timer totals remain exact and the scenario is explicit in the
  spec.
- [SIO/CD polling sees coarser updates] -> Both devices are polled by software
  at field or command granularity; no test depends on 256-cycle granularity.
- [A device deadline is skipped] -> The scheduler still takes the minimum of
  the GPU, slow, DMA, SPU, and run-budget deadlines and services every due
  device with its exact elapsed delta.
