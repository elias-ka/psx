# Spec Delta

## ADDED Requirements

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
