# Spec Delta

## ADDED Requirements

### Requirement: Scheduled runs advance devices by their deadlines

The machine SHALL provide a scheduled run that executes CPU work until the next
device deadline and advances each device by the exact elapsed cycles. The GPU
scanline, SPU sample, DMA completion, and slow-device tick deadlines SHALL be
derived from the device state, and no cycles SHALL be dropped when an event is
serviced late.

#### Scenario: Device deadline

- **WHEN** the scheduled run executes CPU work until a device's deadline
- **THEN** that device advances by the exact cycles elapsed since its previous service

#### Scenario: GPU scanline and field boundary

- **WHEN** the next GPU scanline deadline is reached
- **THEN** the GPU advances every crossed scanline and the field boundary sets the frame-ready flag

#### Scenario: SPU sample deadline

- **WHEN** the scheduled run reaches an SPU sample deadline
- **THEN** the SPU produces the same number of stereo frames as per-instruction stepping over the same cycles

#### Scenario: DMA and interrupt effects are immediate

- **WHEN** an instruction stores to a device register that starts a DMA transfer or acknowledges an interrupt
- **THEN** the effect is serviced before the next CPU block executes

#### Scenario: Late event keeps the total exact

- **WHEN** a block ends after a device deadline has passed
- **THEN** the device is serviced with the full elapsed cycle count and the next deadline is recomputed from its new state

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
