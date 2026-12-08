# Proposal

## Why

A game profile with the JIT disabled shows the block interpreter as the
dominant CPU tier: 64% of wall time on Rayman, 67% on Crash Bandicoot, and 66%
on Symphony of the Night. The per-op local path still paid a variable-shift
lookup to classify each op and wrote four `BlockState` fields that are only
observable at block boundaries.

The op histogram for Rayman (3,000 fields) is dominated by Nop (30%), Lw (20%),
Bne (12%), Addiu (8%), Sw (7%), and Jal (0.7%). Nop runs are almost always a
single op, so run batching cannot help.

## What Changes

- Mark local ops with a `BLOCK_OP_LOCAL` flag when a block is built.
- Test that flag instead of running the `LOCAL_LOW` variable-shift mask for
  every op.
- Remove the per-op `current_pc`, `exception_taken`, `in_delay_slot`, and
  `cycles` stores from the local path; materialize `current_pc` and `cycles`
  at block end or at a side exit, and pass the current PC to the branch link
  handlers.
- Add the local op's fetch cycles directly to `cycles_total` instead of
  staging them in `BlockState::cycles`.

This is an internal interpreter optimization with no guest-visible behavior
change; the change uses `skip_specs: true`.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- None. Registers, PCs, load delay, cycle totals, exceptions, and block
  boundaries are unchanged.

## Impact

- `src/emulator/block_cache.{h,cpp}`: add the local-op flag at decode time.
- `src/emulator/cpu.cpp`: simplify the local-op block runner.
- Verification: the block-versus-single-step differential suite, the
  PeterLemon CPU manifest, the JaCzekanski CPU/GTE manifest, and the GPU/SPU
  suites.
