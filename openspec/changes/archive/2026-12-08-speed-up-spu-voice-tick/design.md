# Design

## Context

`spu_sample_tick` runs once per 44.1 kHz frame. It advances every active voice
and mixes the result. The voice path is scalar state: envelope counters, sweep
counters, the pitch counter, a four-sample history, and Gaussian interpolation.

A temporary profile instrumented `spu_sample_tick` and `voice_tick` with TSC
samples on a representative 3,000-field game run:

| Measurement | Share |
| --- | ---: |
| sample tick: voice loop | 98.7% |
| sample tick: mixing/CD/noise/push | 1.3% |
| voice tick: envelope | 14.5% |
| voice tick: sweep | 14.2% |
| voice tick: Gaussian | 13.3% |
| voice tick: ADPCM block fetch | 3.6% |
| voice tick: other bookkeeping | 54.4% |

The run did 2.21M sample frames and 23.5M active voice ticks. MSVC emitted
out-of-line calls for `voice_tick`, `voice_env_tick`, and `voice_fetch_block`,
and `gauss_interpolate` used four separate indexed lookups into `SPU_GAUSS`.

## Decisions

### D1 - One force-inline macro in base.h

`PSX_FORCEINLINE` is defined once in `base.h` as `__forceinline` on MSVC and
`inline __attribute__((always_inline))` elsewhere. `cpu.cpp` and `spu.cpp` use
it instead of local macros.

### D2 - Inline the voice helpers

`voice_tick`, `voice_env_tick`, `voice_sweep_tick`, `voice_next_sample`,
`gauss_interpolate`, and `clamp_s16` are force-inlined. This removes the
per-voice call boundary and lets the compiler keep voice fields and the mix
accumulators in the surrounding loop. `voice_fetch_block` remains out-of-line
because it is large and runs once per 28 samples.

### D3 - Contiguous Gaussian coefficients

`SPU_GAUSS4[256][4]` is a compile-time table derived from the existing literal
`SPU_GAUSS` table. Each row holds the four taps for one interpolation phase in
history order, so `gauss_interpolate` computes one row address instead of four
different table indices. The per-tap shift and sum order are unchanged.

## Measured result

Wall-clock audio capture tests were too noisy to resolve the change because
they include BIOS boot and the demo CPU loop. The final clean A/B was measured
inside the SPU: both the baseline commit and the optimized tree were built with
the same sampled `__rdtsc` probe around `spu_sample_tick` (one in 16 frames).
Seven alternating runs of the full audio manifest gave:

| Variant | Median TSC ticks/sample |
| --- | ---: |
| baseline | 235.1 |
| optimized | 178.3 |

That is a **24.2% reduction in isolated SPU sample time**, and the optimized
build won all seven pairs. The probe was removed after measurement.

`psx_test_spu --manifest roms/tests/spu_audio_tests.txt` passes all three
capture tests, the register test and host-clock capture pass, and
`ctest -R psx` passes 20/20.

## Rejected alternatives

- **Move the envelope exponential step calculation off the no-step path.** It
  added branches to the common path and regressed the audio capture by about
  5%.
- **Split the mix into a second voice loop.** Results were mixed (PlaySong
  -1.8%, Stereo +3.1%, PADPCM +2.3%); the extra pass and strided reloads did
  not pay.
- **Special-case `advance == 1` in the history shift.** Results were
  inconsistent (Stereo -8.6%, PADPCM +7.0%); the branch and code growth did not
  pay.

## Risks / Trade-offs

- Force-inlining the voice path increases `spu_sample_tick` code size. The
  isolated measurement shows a net win; `voice_fetch_block` stays out-of-line
  to bound the growth.
- `SPU_GAUSS4` adds a 2 KiB table derived from the literal table. The rows are
  contiguous and L1-resident; the literal table remains the source of truth.
