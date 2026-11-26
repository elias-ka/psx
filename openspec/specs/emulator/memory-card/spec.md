# emulator/memory-card Specification

## Purpose

Defines the 128 KiB memory card model in a controller slot: its formatted
directory layout and the read, write, and ID commands used by the BIOS and
games.

## Requirements

### Requirement: The card is a formatted 128 KiB image

A memory card SHALL contain 1024 sectors of 128 bytes. A newly created card
SHALL have the standard header frame `MC`, free directory frames with valid
checksums, the broken-sector list, and the write-test frame, so the BIOS lists
15 free blocks. Card contents SHALL persist across a machine reset.

#### Scenario: Freshly formatted card

- **WHEN** the BIOS card manager browses the card created with the machine
- **THEN** the header is valid and all 15 file blocks are reported free

#### Scenario: Image survives reset

- **WHEN** a sector is written and the machine is reset
- **THEN** the sector still contains the written data

### Requirement: Address 81h selects the memory card

The memory card SHALL accept address `81h` and SHALL NOT respond when the
controller address `01h` is sent to the same port.

#### Scenario: Card does not answer a controller poll

- **WHEN** software polls address `01h` on a port that has a card but no controller
- **THEN** the card does not assert `/ACK`

#### Scenario: Card answers its own address

- **WHEN** software sends address `81h`
- **THEN** the card asserts `/ACK` and accepts a command byte

### Requirement: The read command returns a sector

The read command (`52h`) SHALL return the flag byte, `5Ah`, `5Dh`, the
confirmed sector address, the 128-byte sector, its XOR checksum, and end byte
`47h`. The final byte SHALL NOT assert `/ACK`. A sector outside the card SHALL
answer with a confirmed address of `FFFFh` and abort.

#### Scenario: Read the header sector

- **WHEN** software reads sector 0
- **THEN** the returned sector begins with `MC` and ends with its checksum and
  `47h`

#### Scenario: Invalid sector

- **WHEN** software reads a sector number of `400h` or greater
- **THEN** the confirmed address is `FFFFh` and no data, checksum, or end byte
  follows

### Requirement: The write command stores a sector

The write command (`57h`) SHALL accept a sector address, 128 data bytes, and a
checksum. With a valid checksum it SHALL store the sector and answer `5Ch`,
`5Dh`, and `47h`; with an invalid checksum it SHALL leave the sector unchanged
and answer `4Eh`; an invalid sector SHALL answer `FFh`. The end byte (`47h`,
`4Eh`, or `FFh`) SHALL NOT assert `/ACK`.

#### Scenario: Write then read back

- **WHEN** software writes a sector and later reads the same sector
- **THEN** the read returns the written data

#### Scenario: Bad checksum

- **WHEN** software writes a sector whose checksum does not match its data
- **THEN** the end byte is `4Eh` and the sector keeps its previous contents

#### Scenario: Write packet ends without ACK

- **WHEN** the card sends the end byte of a write packet
- **THEN** it does not assert `/ACK`, so the transfer after the end byte
  produces no card response

### Requirement: The ID command reports card geometry

The ID command (`53h`) SHALL return `5Ah`, `5Dh`, `5Ch`, `5Dh`, `04h`, `00h`,
`00h`, and `80h`. The final byte `80h` SHALL NOT assert `/ACK`.

#### Scenario: Get ID

- **WHEN** software sends the ID command
- **THEN** it receives the documented eight-byte response

#### Scenario: ID packet ends without ACK

- **WHEN** the card sends `80h` as the last ID byte
- **THEN** it does not assert `/ACK` for that byte

### Requirement: The flag byte reports directory state

The card SHALL report flag `08h` after power-on, SHALL clear bit 3 after a
successful write, and SHALL keep bit 2 clear in the absence of a write error.
An unsupported command SHALL reply with the flag byte and then abort the packet
without asserting `/ACK` for further bytes.

#### Scenario: Initial flag

- **WHEN** software issues a command before any write
- **THEN** the flag byte is `08h`

#### Scenario: Flag after a write

- **WHEN** software successfully writes a sector and then issues another command
- **THEN** the flag byte is `00h`

#### Scenario: Unsupported command

- **WHEN** software sends a command other than `52h`, `57h`, or `53h`
- **THEN** the card returns the current flag byte and stops responding to that
  packet

### Requirement: Card initialization completes for present and empty slots

The BIOS card manager SHALL be able to finish initialization when a port holds
a formatted memory card and when a port is empty. A card SHALL respond to
address `81h` and the ID/read commands; an empty port SHALL not assert `/ACK`,
and its absence SHALL be reported without leaving initialization pending
indefinitely.

#### Scenario: Inserted card initializes

- **WHEN** the BIOS card manager sends address `81h` and an ID or read command to a port with a formatted card
- **THEN** the card answers the command sequence and the port reports a ready card

#### Scenario: Empty slot reports absence

- **WHEN** the BIOS card manager polls address `81h` on an empty port
- **THEN** no device asserts `/ACK`, the port reports no card, and initialization continues

#### Scenario: One card and one empty slot

- **WHEN** the BIOS scans a port with a card and a port with no card
- **THEN** both ports finish initialization and the card port remains ready


### Requirement: The card is backed by a host image

When the machine is given a 128 KiB card image path for a port, it SHALL load
that image instead of formatting, SHALL update the image as sectors are written,
and SHALL write the image back before shutdown. Without an image path the card
SHALL be formatted in memory and SHALL persist across a machine reset.

#### Scenario: Existing image loads

- **WHEN** a machine is created with a path to a 128 KiB card image
- **THEN** the card exposes that image's directory and sectors instead of a fresh format

#### Scenario: Writes reach the image

- **WHEN** software writes a sector and the emulator shuts down
- **THEN** the image file contains the written sector

#### Scenario: No image path formats in memory

- **WHEN** no card image path is configured
- **THEN** the card is formatted and the BIOS reports 15 free blocks

#### Scenario: Image survives reset

- **WHEN** a card loaded from an image is reset
- **THEN** its contents are unchanged and no reformat occurs
