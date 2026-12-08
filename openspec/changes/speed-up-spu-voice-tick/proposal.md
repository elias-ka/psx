# Proposal

## Why

The SPU is 10-15% of wall time in representative game runs. A temporary
per-function TSC profile showed almost all of that inside `spu_sample_tick`,
and most of the sample tick inside the per-voice `voice_tick` path: envelope,
sweep, Gaussian interpolation, and voice bookkeeping.

The voice helpers were out-of-line, and the Gaussian interpolation performed
four table lookups with separate index expressions per sample.

## What Changes

- Move the force-inline attribute to `base.h` as `PSX_FORCEINLINE` and use it
  for the CPU block helpers and the SPU hot helpers.
- Force-inline `voice_tick`, `voice_env_tick`, `voice_sweep_tick`,
  `voice_next_sample`, `gauss_interpolate`, and `clamp_s16`.
- Build a contiguous four-tap Gaussian coefficient table indexed by the
  interpolation phase, derived at compile time from the existing literal
  `SPU_GAUSS` table.

This is an internal SPU optimization with no guest-visible behavior change; the
change uses `skip_specs: true`.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- None. Voice samples, envelope/sweep levels, interpolation coefficients, and
  captured audio are unchanged.

## Impact

- `src/core/base.h`: shared force-inline attribute.
- `src/emulator/cpu.cpp`: use the shared attribute.
- `src/emulator/spu.cpp`: voice-path inlining and Gaussian coefficient table.
- Verification: SPU register and audio capture tests, the host-clock capture,
  and the full `ctest -R psx` suite.
