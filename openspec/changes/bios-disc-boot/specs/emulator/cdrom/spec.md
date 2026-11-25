# Spec Delta

## ADDED Requirements

### Requirement: Command pickup and the first response take time

The controller SHALL keep `BUSYSTS` set for a command-pickup delay before
posting the first response. The delay SHALL be about 1.5 ms for normal commands
and about 2.4 ms for `Init`, matching the documented HC05 pickup and
initialization times.

#### Scenario: Normal command pickup

- **WHEN** software writes a normal command
- **THEN** `BUSYSTS` stays set for about 1.5 ms before the acknowledge cause appears

#### Scenario: Init pickup

- **WHEN** software writes `Init`
- **THEN** `BUSYSTS` stays set for about 2.4 ms before the acknowledge cause appears

### Requirement: ReadTOC acknowledges and completes

On a vC1 or later controller, command `1Eh` (`ReadTOC`) SHALL stop any active
read or playback and acknowledge with the status byte, then complete with the
resulting status. The command SHALL NOT deliver TOC bytes; the table is read
with `GetTN` and `GetTD`.

#### Scenario: ReadTOC completes

- **WHEN** software sends command `1Eh`
- **THEN** the controller posts an acknowledge and then a completion, both carrying the status byte

#### Scenario: ReadTOC stops active reading

- **WHEN** `ReadTOC` is sent while a data read is active
- **THEN** the read stops, the reading status bit clears, the motor stays on, and the command completes

#### Scenario: ReadTOC does not deliver TOC data

- **WHEN** the completion response has been read
- **THEN** no data-ready cause or TOC byte stream follows from `ReadTOC` itself
