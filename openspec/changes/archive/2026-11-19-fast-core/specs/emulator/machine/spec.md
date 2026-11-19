# Spec Delta

## MODIFIED Requirements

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
