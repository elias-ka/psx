# Spec Delta

## Purpose

Models the PlayStation expansion-port regions (DEV0/EXP1, DEV8/EXP2, and
DEV1/EXP3) as inert address space, so software that probes them observes
undriven bus data without changing boot behavior. Relocating the windows,
honouring their Delay/Size fields, executing expansion code, DMA channel 5,
and cheat devices are explicitly out of scope.

## ADDED Requirements

### Requirement: Expansion regions read as undriven open bus

Reads of `1F000000h..1F7FFFFFh`, `1F802000h..1F803FFFh`, and
`1FA00000h..1FBFFFFFh` SHALL return an all-ones value for the access width,
writes SHALL be accepted and discarded, and neither SHALL report a bus error.
The same behavior SHALL apply through the KSEG0 and KSEG1 aliases.

#### Scenario: Byte read of DEV0

- **WHEN** software reads one byte from `1F000000h`
- **THEN** the value is `FFh` and no bus error is reported

#### Scenario: Word read of DEV8

- **WHEN** software reads 32 bits from `1F802000h`
- **THEN** the value is `FFFFFFFFh`

#### Scenario: Write is discarded

- **WHEN** software writes to `1F802041h` or `1F000100h`
- **THEN** the write has no effect and the next read returns the open-bus value

#### Scenario: Uncached alias

- **WHEN** software reads `BF802000h`
- **THEN** the value matches the read of `1F802000h`

### Requirement: The boot path does not depend on expansion hardware

The BIOS may read the DEV0 ROM header and POST register, but the emulator SHALL
complete the disc boot without matching an expansion ROM identifier and SHALL
NOT execute code from an expansion region.

#### Scenario: Missing expansion ROM header

- **WHEN** the BIOS compares the DEV0 pre-boot or post-boot identifier
- **THEN** the open-bus bytes do not match and the BIOS calls no entrypoint

#### Scenario: Disc boot completes

- **WHEN** a disc image is booted on a machine with no expansion hardware
- **THEN** boot reaches the loaded executable without an expansion entrypoint

#### Scenario: POST write is harmless

- **WHEN** the BIOS writes the DEV8 POST byte during boot
- **THEN** the write is discarded and boot continues
