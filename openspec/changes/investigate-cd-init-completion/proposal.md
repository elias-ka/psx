# Proposal

## Why

`investigate-sotn-stall` showed that SotN is not stuck on a missing device
register. After the BIOS hands control to the game, SotN spins in its CD
init/retry path at `8001A810`-`8001A9E0`, polling the software state byte at
`80032D80` and the Timer 1 counter. The byte never changes, so after roughly
16 seconds of retries (`0x3C0000` iterations, about 4239 per field) it
force-resets the CD subsystem and then loads normally.

The visible symptom is a black screen and silence for ~16 s before the first
`Init`/`ReadN` sequence. A real console completes this handshake immediately.
The current logs show no CD command between the boot `Nop` and the forced
reset, so the missing piece is a completion or callback that SotN expects but
never receives.

## What Changes

- Trace the first CD wait from both sides: the BIOS IRQ2 handler and SotN's CD
  callback (including the writer of `80032D80`), plus the CD-ROM response queue
  and `HINTSTS`/`HCLRCTL` transitions.
- Compare the observed boot sequence with `ps1_docs/cdr/cdromdrive.md` and
  `ps1_docs/kernelbios/cdrom-functions.md` to name the missing completion.
- Record the result as the input to a fix in the CD-ROM completion/IRQ
  handshake. Do not change emulated behavior in this change.

Out of scope: the trace tooling itself (landed in `investigate-sotn-stall`),
XA/CDDA, CD read speed, and any change to SotN-specific code.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

`emulator/cdrom` only if the investigation proves a documented behavior gap;
otherwise this change stays diagnostic and `skip_specs: true` remains.

## Impact

- Diagnostic only: `--trace-dev` plus command/sector logs already cover register
  accesses; add cycle-stamped CD trace output or a callback hook if needed.
- Hardware references: `ps1_docs/cdr/cdromdrive.md`,
  `ps1_docs/kernelbios/cdrom-functions.md`, `ps1_docs/system/timers.md`.
- No behavior change, no new dependency.
