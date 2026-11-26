# emulator/dma Specification

## Purpose

Defines the CPU-side DMA controller: channel registers, priority/control and
interrupt registers, the OTC reverse-clear transfer, GPU command-list and
block transfers, and CD-ROM sector transfers to RAM.

## Requirements

### Requirement: DMA channel registers are memory-mapped

The DMA controller SHALL expose channels 0 through 6 at `0x1F801080 +
0x10 * N`, with `MADR`, `BCR`, and `CHCR` at offsets `0`, `4`, and `8`, plus
`DPCR` at `0x1F8010F0` and `DICR` at `0x1F8010F4`. `MADR` SHALL retain only
address bits 0 through 23.

#### Scenario: Channel register round trip
- **WHEN** software writes `MADR`, `BCR`, and `CHCR` for a channel and reads them back
- **THEN** the read values match the written fields that the channel documents as writable

#### Scenario: MADR drops upper address bits
- **WHEN** software writes `0x80100010` to a channel's `MADR`
- **THEN** reading `MADR` returns `0x00100010`

### Requirement: Only enabled channels start transfers

A channel SHALL start a requested transfer only when its `DPCR` master-enable
bit is set. A transfer requested while the channel is disabled SHALL begin when
software later enables that channel.

#### Scenario: Disabled channel waits
- **WHEN** software starts an OTC transfer while `DPCR` disables channel 6
- **THEN** no memory is written until channel 6 is enabled

#### Scenario: Enabling starts the waiting channel
- **WHEN** the channel is enabled after a transfer was requested
- **THEN** the pending transfer runs and completes

### Requirement: OTC builds a reverse linked list

Channel 6 in OTC mode SHALL write `BCR` words downward from `MADR`, where each
word contains the address of the next lower word masked to 24 bits, and the
lowest word contains `0xFFFFFF`.

#### Scenario: Four-word OTC transfer
- **WHEN** `MADR` is `0x00100010` and `BCR` is `4`
- **THEN** addresses `0x00100010`, `0x0010000C`, `0x00100008`, and `0x00100004` contain `0x0010000C`, `0x00100008`, `0x00100004`, and `0xFFFFFF`

#### Scenario: OTC maximum size
- **WHEN** `BCR` is zero
- **THEN** the transfer writes `0x10000` words

### Requirement: OTC control fields follow documented hardware

OTC transfers SHALL ignore the direction, address-step, and sync-mode fields
and SHALL require both the start and force bits. On completion `CHCR` SHALL
read back with the start and force bits clear, bit 1 set, and unsupported bits
clear.

#### Scenario: Direction and sync mode are ignored
- **WHEN** a four-word OTC transfer is started with either direction, forward step, or a non-burst sync mode selected
- **THEN** the same reverse list is written

#### Scenario: Start without force does not run
- **WHEN** OTC `CHCR` is written with the start bit set but the force bit clear
- **THEN** no memory is written and the channel remains busy

#### Scenario: OTC readback after completion
- **WHEN** an OTC transfer completes
- **THEN** reading `D6_CHCR` returns `0x00000002`

### Requirement: GPU linked-list DMA forwards node payloads

Channel 2 in linked-list mode SHALL read a header word at `MADR`, interpret
bits 0 through 23 as the next node address and bits 24 through 31 as the number
of payload words, and forward each payload word to GP0 at `0x1F801810`. Header
words SHALL NOT be forwarded to GP0.

#### Scenario: Two-node command list
- **WHEN** the first node has two payload words and points to a second node with three payload words
- **THEN** GP0 receives five words in list order

#### Scenario: Node header is not a GP0 command
- **WHEN** a node header is read from RAM
- **THEN** that header word is not written to the GPU

### Requirement: GPU linked-list DMA completes at the end marker

A linked-list transfer SHALL end when the next-node address is `0xFFFFFF`.
On completion `CHCR` SHALL clear its start bit and `MADR` SHALL read
`0x00FFFFFF`.

#### Scenario: End marker terminates the list
- **WHEN** a node points to `0xFFFFFF`
- **THEN** no further node is fetched and the transfer completes

#### Scenario: Completed list state
- **WHEN** a linked-list transfer finishes
- **THEN** `D2_CHCR` has the start bit clear and `D2_MADR` reads `0x00FFFFFF`

### Requirement: GPU block DMA forwards words to GP0

Channel 2 in block mode SHALL transfer `BCR` block-size times block-count
words from RAM to GP0 when the direction is RAM to device. A block-size or
block-count field of zero SHALL mean `0x10000`.

#### Scenario: RAM-to-GPU block transfer
- **WHEN** the block size is 4, the block count is 3, and the direction is RAM to device
- **THEN** the 12 words following `MADR` are written to GP0 in order

#### Scenario: Zero block fields mean maximum
- **WHEN** the block-size field is zero
- **THEN** that block contains `0x10000` words

### Requirement: DMA completion raises channel interrupts

When a channel completes, the controller SHALL set that channel's flag in
`DICR` only if the channel mask bit and the `DICR` master enable are both set.
It SHALL recompute the master flag as `bit 15 OR (bit 23 AND any channel flag)`.
Completion and the resulting interrupt request SHALL occur after the transfer's
emulated duration, not within the instruction that starts the transfer.

#### Scenario: Enabled channel sets its flag
- **WHEN** a channel with its mask bit and `DICR` master enable set completes
- **THEN** its `DICR` channel flag is set

#### Scenario: Masked channel does not set its flag
- **WHEN** a channel completes while its mask bit is clear
- **THEN** its `DICR` channel flag remains clear

#### Scenario: Master flag follows flags
- **WHEN** any enabled channel flag is set
- **THEN** `DICR` bit 31 reads one

#### Scenario: Completion waits for the transfer
- **WHEN** software starts a GPU DMA transfer
- **THEN** the channel flag and IRQ3 request appear only after the transfer's emulated duration has elapsed

#### Scenario: Handler return is not preempted
- **WHEN** a DMA transfer is started inside an exception handler
- **THEN** the handler returns to the interrupted context before the transfer's interrupt is delivered

### Requirement: DICR flags acknowledge and trigger IRQ3

Writing one to a `DICR` channel flag SHALL clear that flag. A zero-to-one
transition of `DICR` bit 31 SHALL request interrupt source 3.

#### Scenario: Write one clears a flag
- **WHEN** software writes one to a set channel flag
- **THEN** that flag reads zero afterwards

#### Scenario: Completion requests IRQ3
- **WHEN** a completion raises `DICR` bit 31 from zero to one
- **THEN** interrupt source 3 is requested

### Requirement: DMA bus errors are reported

A transfer that addresses memory outside the configured RAM window SHALL stop
and set the `DICR` bus-error flag at bit 15. The bus-error flag SHALL force
`DICR` bit 31.

#### Scenario: Invalid OTC target
- **WHEN** an OTC transfer targets an address outside RAM
- **THEN** the transfer stops and `DICR` bit 15 is set

### Requirement: DMA registers reset to power-on values

Creating or resetting a machine SHALL set `DPCR` to `0x07654321`, `DICR` to
zero, every channel `MADR` and `BCR` to zero, and the OTC `CHCR` to
`0x00000002`.

#### Scenario: Reset values
- **WHEN** a machine is reset
- **THEN** `DPCR` reads `0x07654321`, `DICR` reads zero, and `D6_CHCR` reads `0x00000002`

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

### Requirement: MDEC input and output use DMA channels 0 and 1

The DMA controller SHALL provide channel 0 (MDECin) and channel 1 (MDECout).
Channel 0 SHALL move words from main RAM into the MDEC command/parameter port
in address order. Channel 1 SHALL move decoded words from the MDEC response
port into main RAM. Both channels SHALL honor MADR, BCR, and CHCR addressing
and SHALL complete with the same channel flag and interrupt behavior as the
other channels.

#### Scenario: MDECin feeds the decoder
- **WHEN** channel 0 starts with a block of parameter words
- **THEN** those words reach the decoder in order and the command completes

#### Scenario: MDECout drains the decoder
- **WHEN** channel 1 starts after a decode has produced output
- **THEN** the decoded words are written to main RAM in order and the channel completes

#### Scenario: Completion is observable
- **WHEN** either MDEC channel finishes
- **THEN** its channel flag and the configured interrupt are raised like any other channel

### Requirement: DPCR stores every written bit
The DMA Priority Control Register at `1F8010F0h` SHALL store all 32 bits of a write, including bit 31, and SHALL read them back. The reset value SHALL remain `07654321h`.

#### Scenario: Full-width readback
- **WHEN** software writes `AABBCCDDh` to `1F8010F0h` and reads it back
- **THEN** the value is `AABBCCDDh`

#### Scenario: Reset value is unchanged
- **WHEN** a machine is reset
- **THEN** `DPCR` reads `07654321h`

### Requirement: CHCR is mirrored at the next register slot
Each channel's `CHCR` at `1F8010x8h` SHALL also be reachable at `1F8010xCh`, and both addresses SHALL operate on the same register: a store through either address SHALL apply the channel's control rules, including starting a transfer, and a load through either address SHALL return the same value.

#### Scenario: Write through the mirror
- **WHEN** software writes a start request through `1F8010ACh`
- **THEN** `D2_CHCR` at `1F8010A8h` reads back the same value and the transfer starts

#### Scenario: Write through the primary address
- **WHEN** software writes `D2_CHCR` at `1F8010A8h`
- **THEN** a read of `1F8010ACh` returns the same value

### Requirement: MADR and BCR follow the transfer mode
In SyncMode 0 (burst) a channel SHALL leave `MADR` at its written value for the whole transfer. In SyncMode 1 (request) the channel SHALL advance `MADR` and SHALL decrement `BCR` bits 16 through 31 once per transferred block until zero. In SyncMode 2 (linked list) `MADR` SHALL hold the next node address, or `00FFFFFFh` once the end marker is reached.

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

