# Tasks

## 1. Profile the SPU

- [x] 1.1 Instrument sample-tick and voice-tick sections with sampled TSC; verify the voice loop dominates the sample tick and envelope/sweep/Gaussian/bookkeeping dominate the voice tick
- [x] 1.2 Confirm `voice_tick`, `voice_env_tick`, and `voice_fetch_block` are emitted as out-of-line calls and the Gaussian path uses four separate table indices

## 2. Implement the optimizations

- [x] 2.1 Add `PSX_FORCEINLINE` to `base.h` and replace the local CPU and SPU force-inline macros
- [x] 2.2 Force-inline `voice_tick`, `voice_env_tick`, `voice_sweep_tick`, `voice_next_sample`, `gauss_interpolate`, and `clamp_s16`
- [x] 2.3 Add the compile-time contiguous `SPU_GAUSS4` coefficient table and use it in `gauss_interpolate`
- [x] 2.4 Leave `voice_fetch_block` out-of-line to bound code growth

## 3. Rejected experiments

- [x] 3.1 Move envelope exponential step calculation after the counter wrap; verify audio capture regresses about 5% and revert
- [x] 3.2 Split the voice mix into a second loop; verify mixed results and revert
- [x] 3.3 Special-case `advance == 1` in the history shift; verify inconsistent results and revert

## 4. Verification and evidence

- [x] 4.1 Build the clean tree and run `ctest -R psx`; verify 20/20 pass
- [x] 4.2 Run the SPU audio manifest and host-clock capture; verify all pass
- [x] 4.3 Build the baseline and optimized trees with the same sampled TSC probe; verify the optimized build wins all seven pairs and reduces isolated SPU sample time by 24.2%
- [x] 4.4 Run clang-format on the changed files; verify no formatting violations

## Workflow follow-up

- Archive the change with the profile, isolated measurement, and rejected alternatives recorded.
