# emulator/dma Spec Delta

## ADDED Requirements

### Requirement: DPCR stores every written bit

The DMA Priority Control Register at `1F8010F0h` SHALL store all 32 bits of a
write, including bit 31, and SHALL read them back. The reset value SHALL remain
`07654321h`.

#### Scenario: Full-width readback

- **WHEN** software writes `AABBCCDDh` to `1F8010F0h` and reads it back
- **THEN** the value is `AABBCCDDh`

#### Scenario: Reset value is unchanged

- **WHEN** a machine is reset
- **THEN** `DPCR` reads `07654321h`

### Requirement: CHCR is mirrored at the next register slot

Each channel's `CHCR` at `1F8010x8h` SHALL also be reachable at `1F8010xCh`,
and both addresses SHALL operate on the same register: a store through either
address SHALL apply the channel's control rules, including starting a transfer,
and a load through either address SHALL return the same value.

#### Scenario: Write through the mirror

- **WHEN** software writes a start request through `1F8010ACh`
- **THEN** `D2_CHCR` at `1F8010A8h` reads back the same value and the transfer
  starts

#### Scenario: Write through the primary address

- **WHEN** software writes `D2_CHCR` at `1F8010A8h`
- **THEN** a read of `1F8010ACh` returns the same value

### Requirement: MADR and BCR follow the transfer mode

In SyncMode 0 (burst) a channel SHALL leave `MADR` at its written value for the
whole transfer. In SyncMode 1 (request) the channel SHALL advance `MADR` and
SHALL decrement `BCR` bits 16 through 31 once per transferred block until zero.
In SyncMode 2 (linked list) `MADR` SHALL hold the next node address, or
`00FFFFFFh` once the end marker is reached.

#### Scenario: Burst mode leaves MADR alone

- **WHEN** a CD-ROM sector transfer runs in SyncMode 0
- **THEN** `D3_MADR` still reads the address software wrote

#### Scenario: Request mode consumes the block count

- **WHEN** a SyncMode 1 transfer with three blocks completes
- **THEN** `BCR` bits 16 through 31 read zero and `MADR` reads the end address

#### Scenario: Linked list ends at the marker

- **WHEN** a SyncMode 2 list reaches `00FFFFFFh`
- **THEN** `D2_MADR` reads `00FFFFFFh`

#### Scenario: Device-to-RAM list still walks the nodes

- **WHEN** a SyncMode 2 transfer runs in the device-to-RAM direction
- **THEN** `MADR` follows the node addresses even though no data is moved
