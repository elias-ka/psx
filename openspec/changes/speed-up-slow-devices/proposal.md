# Proposal

## Why

The slow-device service runs every 768 CPU cycles by specification. A
3,000-field profile shows the CD-ROM section at 61-88 ms, timers at 70-101 ms,
and SIO at 20-28 ms, with the CD IRQ level additionally synchronized twice per
slow service and the SPU IRQ level twice per SPU service. Most slow services
run while the drive is idle, no SIO request is pending, and no timer event is
due.

## What Changes

- Give `cdrom_step` an idle early-out: when no timer is pending, no seek or
  sector delivery is in flight, and no response can become visible, return
  without decrementing timers or probing the response queues.
- Remove the duplicate CD-ROM IRQ sync from the slow service and the duplicate
  SPU IRQ sync from the SPU service; the surrounding due-service pass still
  synchronizes both levels before updating the CPU interrupt line.
- Skip the SIO step calls when no SIO request is pending or maturing.
- Fast-path aligned 16-bit timer register reads and four-byte CD-ROM data
  reads.

This is an internal device-service optimization with no guest-visible behavior
change; the change uses `skip_specs: true`.

## Capabilities

### New Capabilities

- None.

### Modified Capabilities

- None. Timer values and flags, CD commands/responses/sector delivery, SIO
  interrupt timing, and interrupt levels are unchanged.

## Impact

- `src/emulator/cdrom.cpp`: idle step path and data-word read.
- `src/emulator/machine.cpp`: slow/SPU service sync and SIO call guards.
- `src/emulator/timers.cpp`: 16-bit register read fast path.
- Verification: the timer/CD/SIO differential tests in `psx_test` and
  `ctest -R psx`.
