# Spec Delta

## RENAMED Requirements

- FROM: `### Requirement: Cached blocks are built only from main RAM`
- TO: `### Requirement: Cached blocks are built only from RAM or BIOS ROM`

## MODIFIED Requirements

### Requirement: Cached blocks are built only from RAM or BIOS ROM

The cache SHALL hold blocks fetched from main RAM above the first 64 KiB or
from read-only BIOS ROM. Scratchpad, I/O, and other non-cacheable fetches SHALL
use the one-instruction path. RAM and BIOS fetch costs SHALL follow the address
actually used; BIOS blocks SHALL be invalidated by a mapping change or reset.

#### Scenario: RAM block is cached

- **WHEN** the CPU repeatedly executes a straight-line sequence from main RAM above the first 64 KiB
- **THEN** the sequence is cached and later executions use the cached block

#### Scenario: BIOS fetch uses the single-step path

- **WHEN** a BIOS instruction is fetched before its block is cached or when the block is not eligible for caching
- **THEN** that instruction executes through the one-instruction path

#### Scenario: BIOS ROM block is cached

- **WHEN** the CPU repeatedly executes a straight-line sequence from read-only BIOS ROM
- **THEN** the sequence is cached after the hot threshold and later executions use the cached block with the BIOS fetch cost of its address

#### Scenario: Scratchpad and I/O fetches are not cached

- **WHEN** the CPU fetches from the scratchpad or from I/O space
- **THEN** the fetch follows the existing single-step rules, including any fetch fault

#### Scenario: Low RAM is not cached

- **WHEN** the CPU executes code in the first 64 KiB of physical main RAM
- **THEN** the one-instruction path executes it so kernel-patched handlers stay coherent

#### Scenario: RAM mirror fetch cost

- **WHEN** the same RAM code executes through KUSEG, KSEG0, and KSEG1 addresses
- **THEN** each path charges that address's documented fetch cost

#### Scenario: BIOS mapping change

- **WHEN** the BIOS mirror configuration changes
- **THEN** cached BIOS blocks built under the old mapping are not reused

### Requirement: Fastmem accesses match checked accesses

An access performed through the guest window SHALL return or store the same
value and consume the same cycles as the checked bus path, including RAM
mirrors, BIOS reads, scratchpad accesses, alignment faults, and load-delay
behavior. A direct access that cannot complete through the window SHALL take
the checked path and leave the block with pc, registers, pending loads, and
cycles exactly as the block interpreter.

#### Scenario: RAM load and store

- **WHEN** a generated RAM load or store runs through the window
- **THEN** the value or memory effect and the consumed cycles match the checked path

#### Scenario: RAM mirror alias

- **WHEN** the same physical RAM byte is accessed through a mirror alias
- **THEN** the window and the checked path observe the same value

#### Scenario: BIOS read

- **WHEN** a generated read targets BIOS ROM
- **THEN** the value matches the checked path and the consumed cycles include the documented ROM cost

#### Scenario: Scratchpad access

- **WHEN** a generated access targets the scratchpad through a valid alias
- **THEN** the value or memory effect and the one-cycle data cost match the checked path

#### Scenario: Misaligned access

- **WHEN** a generated access is misaligned for its width
- **THEN** it faults and raises the documented address exception rather than performing a host access

#### Scenario: Device or unmapped access

- **WHEN** a generated access targets I/O or an unmapped address that is not directly accessible through the window
- **THEN** it completes exactly once through the checked path and the block stops with the architectural state and cycles of the block interpreter
