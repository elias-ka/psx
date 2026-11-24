# Proposal

## Why

SotN boots from its disc, passes the `sim:` probe, initializes the pad driver,
loads `DRA.BIN` and `F_MAP.BIN`, then stops. The CD trace ends with a successful
`Pause`, the GPU issues no commands during a later field, and VRAM is empty.
The current diagnostics cannot tell whether the game is polling the CD-ROM
sound-map registers, the SPU, the memory card, a timer, or spinning in loaded
code, because `--trace-cd` logs only commands and `--trace-gpu` logs only one
field's GP0 commands.

## What Changes

- Add a diagnostic `--trace-dev PATH` mode scoped to the existing
  `--trace-field`. For that field only, log device register accesses with the
  field, cycle, PC, direction, region, offset, and value. Cover the CD-ROM
  window (including the sound-map banks and `HSTS`), SPU, MDEC, DMA, SIO0,
  timers, and interrupt registers.
- Add a block-granular PC histogram for the traced field: the hottest PCs, plus
  the last few block entry PCs, so a polling loop is visible even when the
  register it polls is not the obvious one.
- Use the trace on SotN at the stall field to identify the blocking PC and
  register, and record the finding as the input to a separate fix.
- Keep the trace off by default. When no `--trace-dev` path is supplied, the
  device callbacks pay one null check.

Out of scope: fixing the SotN stall in this change, implementing XA or the
CD-ROM sound map, a general tracing framework, CPU instruction tracing, and any
performance work.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

None. This is diagnostic tooling; it does not change emulated behavior. The
change sets `skip_specs: true`.

## Impact

- `src/v2/main.cpp`: the `--trace-dev` option, the trace window, and the file.
- `src/v2/machine.{h,cpp}`: a trace pointer and hooks in the device callbacks;
  the SPU, MDEC, and DMA callbacks pass the machine so the PC is available.
- `src/v2/test_base.cpp`: an optional smoke test that the trace records a known
  register access and emits the histogram. No hardware behavior test changes.
- Hardware references: `ps1_docs/system/iomap.md` for the register windows,
  `ps1_docs/cdr/cdromdrive.md` for the CD-ROM banks and `HSTS`, and
  `ps1_docs/spu/soundprocessingunitspu.md` for the SPU registers.
- No new dependency and no behavior change when the flag is absent.
