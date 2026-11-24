# emulator/machine Specification

## Purpose

Owns the persistent arena that backs all emulated state, and defines machine creation, reset, and per-frame lifetime boundaries.

## Requirements

### Requirement: Machine owns long-lived state
A machine SHALL allocate all long-lived emulated state from a persistent arena bound at creation. Creating or resetting the machine SHALL NOT use general-purpose heap allocation.

#### Scenario: Create a machine
- **WHEN** a machine is created with a persistent arena
- **THEN** the machine, its buses, CPUs, and device state live in persistent arena memory

#### Scenario: State survives frames
- **WHEN** multiple emulated frames run
- **THEN** long-lived machine state remains valid without reallocation between frames

### Requirement: Reset restores power-on state
Resetting a machine SHALL restore CPU and device state to their documented power-on values while preserving arena ownership and allocated storage capacity.

#### Scenario: Reset after mutation
- **WHEN** CPU registers and device state have been modified and the machine is reset
- **THEN** registers and device state return to power-on values without reallocating persistent storage

### Requirement: Devices do not allocate independently
Device state SHALL be owned by the machine and stored in persistent arena memory. Devices SHALL NOT allocate independent long-lived state while the machine is running.

#### Scenario: Frame execution does not allocate
- **WHEN** a frame runs with devices active
- **THEN** no new persistent allocation occurs outside the machine's arenas

### Requirement: Machine steps advance time by the CPU step's cycles

A machine step SHALL account for the cycle count reported by the CPU step and
return that count. The GPU, timers, SIO0, CD-ROM, and DMA SHALL advance by the
cycles they have not yet consumed, on that step or at a device boundary at most
32 cycles later. The SPU SHALL advance by those cycles under the cycle clock,
and only on host request under the host clock. Device time SHALL NOT advance by
a fixed per-step constant, and batching SHALL NOT drop cycles.

#### Scenario: Integer step

- **WHEN** the CPU executes a NOP
- **THEN** every device is owed one more cycle

#### Scenario: Load step

- **WHEN** the CPU executes a load from main RAM
- **THEN** every device is owed seven more cycles

#### Scenario: Batch boundary

- **WHEN** thirty-two cycles of NOPs have executed since the last device update
- **THEN** every device has advanced by exactly thirty-two cycles

#### Scenario: Field cadence

- **WHEN** the machine runs NOPs until one NTSC field completes
- **THEN** the elapsed cycles match the documented field duration

#### Scenario: DMA completion follows instruction time

- **WHEN** a DMA transfer is started by an instruction step
- **THEN** its completion interrupt arrives after the transfer's emulated duration in those same cycles

#### Scenario: Audio follows instruction time

- **WHEN** 768 cycles have elapsed on a machine using the cycle clock with an audio sink
- **THEN** the SPU has delivered one stereo frame to that sink

#### Scenario: Host clock replaces instruction time for the SPU

- **WHEN** a field runs on a machine using the host clock and the host requests 735 frames afterward
- **THEN** the SPU advances by exactly 735 frames while the other devices advance by the field's cycles
