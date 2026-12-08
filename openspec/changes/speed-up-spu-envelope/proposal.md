# Proposal

## Why

`voice_env_tick` (`src/emulator/spu.cpp`) runs per active voice per
44.1 kHz frame and re-tests three flags latched at phase start
(`env_exponential`, `env_decreasing`, `env_never_steps`) on every tick,
including ticks that then early-return at the counter gate; the
exponential-decreasing path also divides per tick. The archived SPU
profile puts the envelope at 14.5% of the voice tick and the SPU at
10-15% of wall time. A prior non-template attempt to move the exponential
calculation off the no-step path regressed ~5%, so this change is gated on
the same isolated A/B measurement that caught that regression.

## What Changes

- Pack the latched flags into one `env_mode` byte set in
  `voice_env_begin`; dispatch per tick to
  `voice_env_tick<Exp, Dec, Never>` (8 instantiations), removing the mode
  branches and, for 6 of 8 modes, the division.
- Keep the tick outlined (not force-inlined into the sample loop) unless
  the A/B measurement proves inlining helps.

Internal optimization, no guest-visible change; `skip_specs: true`.
Out of scope: sweep/noise/PMON template splits (predictable, rare),
resampling, mixing, CDDA/XA paths.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- None. Envelope levels, phase transitions, and audio output unchanged.

## Impact

- Affected subsystem: emulator SPU (`src/emulator/spu.cpp`,
  `src/emulator/spu.h` voice state).
- Reference: `ps1_docs/spu/soundprocessingunitspu.md` ADSR generator
  (behavior unchanged).
- Verification: SPU tests in `ctest -R psx`, isolated TSC A/B on the
  sample tick per the archived SPU methodology, clean-build budget.
