# Spec Delta

## MODIFIED Requirements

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
