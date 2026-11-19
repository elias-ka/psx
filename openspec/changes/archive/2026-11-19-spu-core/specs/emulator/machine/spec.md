# Spec Delta

## MODIFIED Requirements

### Requirement: Machine steps advance time by the CPU step's cycles

A machine step SHALL advance the GPU, timers, SIO0, CD-ROM, DMA, and SPU by the cycle count reported by the CPU step, and SHALL return that count. Device time SHALL NOT advance by a fixed per-step constant.

#### Scenario: Integer step

- **WHEN** the CPU executes a NOP
- **THEN** every device advances by one cycle

#### Scenario: Load step

- **WHEN** the CPU executes a load from main RAM
- **THEN** every device advances by seven cycles

#### Scenario: Field cadence

- **WHEN** the machine runs NOPs until one NTSC field completes
- **THEN** the elapsed cycles match the documented field duration

#### Scenario: DMA completion follows instruction time

- **WHEN** a DMA transfer is started by an instruction step
- **THEN** its completion interrupt arrives after the transfer's emulated duration in those same cycles

#### Scenario: Audio follows instruction time

- **WHEN** a machine step reports 768 cycles on a machine with an audio sink
- **THEN** the SPU delivers one stereo frame to that sink
