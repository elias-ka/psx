# Spec Delta

## ADDED Requirements

### Requirement: CD-ROM DMA reads sector data into RAM

Channel 3 in block mode SHALL transfer data from the CD-ROM data port to RAM
when the direction is device to RAM. Each 32-bit word SHALL be assembled from
four successive data-port byte reads. On completion the channel SHALL clear its
start bit and apply the existing `DICR` completion and interrupt rules. A
transfer started before a sector is prepared SHALL complete and release the
channel rather than leaving it busy.

#### Scenario: Sector transfer to RAM

- **WHEN** channel 3 is started with direction device to RAM and a block of 512 words after a sector is prepared
- **THEN** the 2048 sector bytes appear at `MADR` in ascending address order

#### Scenario: Completion follows the channel rules

- **WHEN** the transfer finishes
- **THEN** `D3_CHCR` has its start bit clear and the channel's `DICR` flag and interrupt request follow the enabled and masked rules

#### Scenario: No prepared data

- **WHEN** channel 3 is started with no prepared sector
- **THEN** the transfer completes and clears the start bit instead of leaving the channel busy
