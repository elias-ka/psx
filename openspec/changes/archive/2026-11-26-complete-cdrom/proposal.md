# Proposal

## Why

The CD-ROM controller already has a cause queue and a periodic sector event,
but command pickup is one fixed delay class, drive-generated causes share the
command queue without the documented inter-interrupt spacing, and a second
command written while one is pending simply replaces it. Guest code that
follows the HC05 protocol can therefore see a sector cause where it expects a
command response, or lose the response to a command that was still in flight.
Close those timing and ordering gaps and verify every required command against
the hardware reference.

## What Changes

- Command pickup: keep the documented ~1.5 ms normal and ~2.4 ms `Init`
  delays, add the longer pickup measured with a disc mounted, and carry the
  elapsed time into a command that replaces a pending one.
- Cause delivery: keep drive-generated (sector) causes in a separate queue from
  command responses, deliver them only when no command response is pending, and
  space consecutive interrupts by the documented minimum so a game cannot read
  a sector response where it expects a command response.
- Command replacement: a command written while another is pending follows one
  deterministic rule instead of being silently dropped, and cannot discard a
  cause that is already queued.
- Sector delivery: keep one visible data-ready cause at a time and the newest
  sector, and hold a sector cause back until the command that will read it has
  posted its own response.
- Conformance pass: check each required command's parameter counts, status
  bytes, result bytes, and ACK/complete split against the reference, and record
  any deliberate deviations.
- **Out of scope**: disc image parsing (`src/v2/disc.cpp`), subchannel Q
  replacement, VideoCD, XA-ADPCM decoding into the SPU beyond the existing CD
  audio frame source, and game-specific timing patches.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/cdrom`: command pickup delay classes, drive-cause queueing and
  interrupt spacing, and command replacement while a command is pending.

## Impact

- `src/v2/` subsystem: `cdrom.cpp`/`cdrom.h` (command table, pickup delays,
  separate drive-cause queue, replacement rule), `machine.cpp` (IRQ2 sync and
  the drive event), `dma.cpp` (CD-ROM request from `BFRD`), and the debug state
  schema for the queue and timing fields.
- Validation: BIOS disc boot, Rayman PAL boot, `ctest`, and the existing ROM
  suites. `psx2_test` stays library-only.
- Hardware references: `ps1_docs/cdr/cdromdrive.md`,
  `ps1_docs/cdr/cdromdrive-overview.md`,
  `ps1_docs/cdr/cdrominternalinfoonpsxcdromcontroller.md`,
  `ps1_docs/system/interrupts.md`, and `ps1_docs/system/dmachannels.md`.
