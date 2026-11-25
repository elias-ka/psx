# emulator/bus Spec Delta

## MODIFIED Requirements

### Requirement: Mirrors follow memory control

The bus SHALL apply RAM and BIOS mirror configuration from the memory control
registers. `DRAM_CTRL` (`1F801060h`) bits 8 through 11 SHALL select the main RAM
bank sizes and therefore the extent of the RAM mirror window, and SHALL be
writable and readable through the bus. The reset value SHALL be the BIOS default
`00000B88h`, which describes an 8 MiB bank and leaves the 2 MiB of physical RAM
mirrored through the first 8 MiB.

#### Scenario: Default RAM mirror

- **WHEN** the machine resets and software reads `1F801060h`
- **THEN** the value is `00000B88h` and addresses in the first 8 MiB alias the
  same 2 MiB of RAM as the primary range

#### Scenario: Shrinking the RAM window

- **WHEN** software writes `1F801060h` to select a single 2 MiB bank
- **THEN** only the first 2 MiB alias RAM and the former mirrors above 2 MiB are
  no longer served as RAM

#### Scenario: BIOS mirror enabled

- **WHEN** software enables the BIOS mirror
- **THEN** the mirrored addresses access the same BIOS contents as the primary range

#### Scenario: Other DRAM_CTRL bits are preserved

- **WHEN** software writes `1F801060h` and reads it back
- **THEN** the write is observed, including the refresh and waitstate bits
  outside the bank-size field
