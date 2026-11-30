# Spec Delta

## MODIFIED Requirements

### Requirement: Machine steps advance time by the CPU step's cycles

A machine step SHALL account for the cycle count reported by the CPU step and
return that count. The GPU, timers, SIO0, CD-ROM, and DMA SHALL advance by the
cycles they have not yet consumed, on that step or at a device boundary at most
256 cycles later. The SPU SHALL advance by those cycles under the cycle clock,
and only on host request under the host clock. Device time SHALL NOT advance by
a fixed per-step constant, and batching SHALL NOT drop cycles.

#### Scenario: Integer step

- **WHEN** the CPU executes a NOP
- **THEN** every device is owed one more cycle

#### Scenario: Load step

- **WHEN** the CPU executes a load from main RAM
- **THEN** every device is owed seven more cycles

#### Scenario: Batch boundary

- **WHEN** 256 cycles of NOPs have executed since the last device update
- **THEN** every device has advanced by exactly 256 cycles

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

## ADDED Requirements

### Requirement: Scheduled batching preserves device deadline precision

A scheduled run SHALL bound the slow-device batch at 256 CPU cycles while the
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
- **THEN** the interrupt is raised no later than 256 cycles after the event
