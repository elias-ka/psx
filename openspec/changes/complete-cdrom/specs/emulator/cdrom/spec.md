# Spec Delta

## MODIFIED Requirements

### Requirement: Command pickup and the first response take time

The controller SHALL keep `BUSYSTS` set for a command-pickup delay before
posting the first response. The delay SHALL be about 1.5 ms for normal commands
and about 2.4 ms for `Init`, matching the documented HC05 pickup and
initialization times. The pickup SHALL take longer when a disc is mounted than
with an empty drive. A command that replaces one still pending SHALL inherit the
elapsed part of the delay instead of restarting it.

#### Scenario: Normal command pickup

- **WHEN** software writes a normal command
- **THEN** `BUSYSTS` stays set for about 1.5 ms before the acknowledge cause
  appears

#### Scenario: Init pickup

- **WHEN** software writes `Init`
- **THEN** `BUSYSTS` stays set for about 2.4 ms before the acknowledge cause
  appears

#### Scenario: Disc present takes longer

- **WHEN** the same command is written once with a disc mounted and once with
  an empty drive
- **THEN** the disc-present pickup delay is longer

#### Scenario: Replacement inherits the delay

- **WHEN** a command replaces one that has already spent part of its pickup
  delay
- **THEN** the replacement is not held for a full fresh delay

## ADDED Requirements

### Requirement: Drive causes wait for a pending command response

A drive-generated cause (data ready, end, or error) SHALL NOT become visible
while a command response is pending or visible. The controller SHALL hold it
until the command response has been cleared, then post it after at least the
minimum spacing between consecutive interrupts.

#### Scenario: Sector decoded during a command

- **WHEN** a sector becomes ready while an acknowledge cause is still visible
- **THEN** `HINTSTS` keeps showing the acknowledge until software clears it

#### Scenario: Drive cause follows the command

- **WHEN** software clears the command cause
- **THEN** the held drive cause becomes visible only after the minimum
  inter-interrupt spacing

#### Scenario: Command result is not replaced

- **WHEN** software reads the result FIFO for a command while a sector is
  waiting
- **THEN** the bytes belong to the command response, not to the sector

### Requirement: A second command is handled deterministically

Writing a command while another command is latched but not yet executed SHALL
follow one rule. A new command that requires at least as many parameters as the
latched one SHALL replace it and inherit its remaining pickup delay. Otherwise
the controller SHALL clear the parameter FIFO and keep the latched command,
which then completes with the incorrect-parameter error. Replacing a command
SHALL NOT clear a cause that is already queued.

#### Scenario: A command with more parameters replaces the pending one

- **WHEN** `ReadN` is pending and software writes `Setloc` with its parameters
- **THEN** `Setloc` is acknowledged and `ReadN` posts no response

#### Scenario: A command with fewer parameters is refused

- **WHEN** `Setloc` is pending and software writes `ReadN` before `Setloc`
  executes
- **THEN** `Setloc` keeps the slot, its cleared parameter FIFO produces the
  incorrect-parameter error, and `ReadN` posts no response

#### Scenario: Replacement keeps queued causes

- **WHEN** a command is replaced while a completion cause is still queued
- **THEN** that cause is still delivered after the replacement's own response
