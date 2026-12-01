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
768 cycles later. The SPU SHALL advance by those cycles under the cycle clock,
and only on host request under the host clock. Device time SHALL NOT advance by
a fixed per-step constant, and batching SHALL NOT drop cycles.

#### Scenario: Integer step

- **WHEN** the CPU executes a NOP
- **THEN** every device is owed one more cycle

#### Scenario: Load step

- **WHEN** the CPU executes a load from main RAM
- **THEN** every device is owed seven more cycles

#### Scenario: Batch boundary

- **WHEN** 768 cycles of NOPs have executed since the last device update
- **THEN** every device has advanced by exactly 768 cycles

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

### Requirement: Scheduled runs advance devices by their deadlines

The machine SHALL provide a scheduled run that executes CPU work until the next
device deadline and advances each device by the exact elapsed cycles. The GPU
scanline, DMA completion, slow-device tick, and, under the cycle clock, SPU
sample deadlines SHALL be derived from the device state. No cycles SHALL be
dropped when an event is serviced late. Under the host clock the SPU advances
from the host request instead of a sample deadline.

#### Scenario: Device deadline

- **WHEN** the scheduled run executes CPU work until a device's deadline
- **THEN** that device advances by the exact cycles elapsed since its previous service

#### Scenario: GPU scanline and field boundary

- **WHEN** the next GPU scanline deadline is reached
- **THEN** the GPU advances every crossed scanline and the field boundary sets the frame-ready flag

#### Scenario: SPU sample deadline

- **WHEN** the scheduled run reaches an SPU sample deadline under the cycle clock
- **THEN** the SPU produces the same number of stereo frames as per-instruction stepping over the same cycles

#### Scenario: DMA and interrupt effects are immediate

- **WHEN** an instruction stores to a device register that starts a DMA transfer or acknowledges an interrupt
- **THEN** the effect is serviced before the next CPU block executes

#### Scenario: Late event keeps the total exact

- **WHEN** a block ends after a device deadline has passed
- **THEN** the device is serviced with the full elapsed cycle count and the next deadline is recomputed from its new state

### Requirement: Scheduled batching preserves device deadline precision

A scheduled run SHALL bound the slow-device batch at 768 CPU cycles while the
GPU scanline, SPU sample, DMA completion, and run budget deadlines keep their
existing precision. A late service SHALL receive the exact elapsed cycles, and
no device deadline SHALL be skipped or rounded away.

#### Scenario: GPU scanline
- **WHEN** a scheduled run reaches a GPU scanline deadline
- **THEN** the GPU advances by the exact elapsed cycles and the slow devices advance by at most the same elapsed cycles

#### Scenario: SPU sample
- **WHEN** a scheduled run reaches an SPU sample deadline under the cycle clock
- **THEN** the SPU produces the same number of stereo frames as per-instruction stepping over the same cycles

#### Scenario: Slow-device lateness
- **WHEN** the CPU block overshoots the slow-device batch boundary
- **THEN** the timers, SIO, and CD-ROM receive the full elapsed cycle count, so their state does not drift

#### Scenario: Timer interrupt latency
- **WHEN** a timer compare or overflow event falls inside a slow-device batch
- **THEN** the interrupt is raised no later than 768 cycles after the event

### Requirement: Scheduled runs stop at external boundaries

A scheduled run SHALL stop at a field boundary, at a registered observation PC,
or when its cycle budget is exhausted. It SHALL report the cycles it consumed,
and observation granularity SHALL be bounded by one executed block.

#### Scenario: Frame boundary

- **WHEN** a scheduled run reaches a field boundary
- **THEN** it stops with the frame-ready flag set and reports the elapsed cycles

#### Scenario: Observation PC

- **WHEN** the next instruction is a registered observation PC
- **THEN** the run stops before executing it and reports the stop

#### Scenario: Cycle budget

- **WHEN** a scheduled run consumes its cycle budget
- **THEN** it stops and reports the consumed cycles without dropping device time

#### Scenario: Interrupt observation is block-granular

- **WHEN** a device raises an interrupt between two CPU blocks
- **THEN** the interrupt is visible at the next block boundary and is taken before that block executes

#### Scenario: Precise stepping is preserved

- **WHEN** a caller uses the one-instruction machine step
- **THEN** the device advance and cycle reporting retain the existing per-instruction behavior
