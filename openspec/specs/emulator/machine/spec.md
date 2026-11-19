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

A machine step SHALL account for the cycle count reported by the CPU step and SHALL return that count. The GPU, timers, SIO0, CD-ROM, DMA, and SPU SHALL each advance by the total cycles they have not yet consumed, either on that step or at a device-update boundary at most 32 cycles later. Device time SHALL NOT advance by a fixed per-step constant, and no cycles SHALL be dropped when steps are batched.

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

- **WHEN** 768 cycles have elapsed on a machine with an audio sink
- **THEN** the SPU has delivered one stereo frame to that sink
