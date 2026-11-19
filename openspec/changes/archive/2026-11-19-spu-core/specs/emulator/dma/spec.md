# Spec Delta

## ADDED Requirements

### Requirement: Channel 4 transfers sample data between RAM and SPU memory

Channel 4 SHALL move words between main RAM at `MADR` and the SPU data port. A
RAM-to-device direction SHALL write RAM words into SPU sample RAM, and
device-to-RAM SHALL read sample RAM into RAM, both advancing through the SPU
transfer address. Burst mode SHALL use `BCR` as a word count and request mode
SHALL use its block size and block count, with zero meaning `0x10000`. `MADR`
SHALL advance by four bytes per word.

#### Scenario: RAM to SPU transfer stores sample data
- **WHEN** channel 4 is started with the RAM-to-device direction and a transfer address set
- **THEN** the RAM words following `MADR` appear in SPU sample RAM starting at that address, in order

#### Scenario: SPU to RAM transfer returns sample data
- **WHEN** sample RAM holds known values and channel 4 is started with the device-to-RAM direction
- **THEN** those halfwords appear in RAM at `MADR` in ascending address order

#### Scenario: Zero block fields mean maximum
- **WHEN** a request-mode transfer has a block-size field of zero
- **THEN** that block contains `0x10000` words

#### Scenario: Completion clears the start bit
- **WHEN** a channel 4 transfer finishes
- **THEN** `D4_CHCR` has its start bit clear and the channel's `DICR` flag and interrupt request follow the enabled and masked rules

### Requirement: Channel 4 only moves data in a matching SPU transfer mode

A channel 4 transfer SHALL have no effect on sample RAM unless the SPU transfer
mode matches its direction: RAM-to-device requires the DMA-write mode and
device-to-RAM requires the DMA-read mode. The channel SHALL still complete and
release its start bit.

#### Scenario: Transfer in the wrong mode moves nothing
- **WHEN** channel 4 is started for RAM-to-device while the SPU is not in DMA-write mode
- **THEN** sample RAM is unchanged and the channel completes

#### Scenario: Matching mode moves data
- **WHEN** channel 4 is started for RAM-to-device after software selects DMA-write mode and observes it in the status register
- **THEN** the RAM words are stored in sample RAM
