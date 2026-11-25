# emulator/bus Specification

## Purpose

Decodes CPU addresses into physical memory and device accesses while preserving PS1 aliasing, mirroring, access widths, and MMIO side effects.

## Requirements

### Requirement: Aliases resolve to physical addresses
The bus SHALL normalize KUSEG, KSEG0, and KSEG1 addresses to a physical address before decoding, so aliases of the same physical location access the same storage.

#### Scenario: RAM aliases
- **WHEN** the same RAM byte is read through KUSEG, KSEG0, and KSEG1 addresses
- **THEN** all three reads return the same value

#### Scenario: Write through an alias
- **WHEN** a value is written through one RAM alias and read through another
- **THEN** the read observes the written value

### Requirement: Core memory regions are served
The bus SHALL serve main RAM, BIOS ROM, and scratchpad from their documented physical ranges. Reads and writes SHALL address the same backing storage for each region.

#### Scenario: RAM round trip
- **WHEN** a value is written to RAM and read back
- **THEN** the read returns the written value

#### Scenario: BIOS is read-only
- **WHEN** a write targets BIOS ROM
- **THEN** the BIOS contents are not modified

#### Scenario: Scratchpad round trip
- **WHEN** a value is written to the scratchpad and read back
- **THEN** the read returns the written value

### Requirement: Mirrors follow memory control
The bus SHALL apply RAM and BIOS mirror configuration from the memory control registers. `DRAM_CTRL` (`1F801060h`) bits 8 through 11 SHALL select the main RAM bank sizes and therefore the extent of the RAM mirror window, and SHALL be writable and readable through the bus. The reset value SHALL be the BIOS default `00000B88h`, which describes an 8 MiB bank and leaves the 2 MiB of physical RAM mirrored through the first 8 MiB.

#### Scenario: Default RAM mirror
- **WHEN** the machine resets and software reads `1F801060h`
- **THEN** the value is `00000B88h` and addresses in the first 8 MiB alias the same 2 MiB of RAM as the primary range

#### Scenario: Shrinking the RAM window
- **WHEN** software writes `1F801060h` to select a single 2 MiB bank
- **THEN** only the first 2 MiB alias RAM and the former mirrors above 2 MiB are no longer served as RAM

#### Scenario: BIOS mirror enabled
- **WHEN** software enables the BIOS mirror
- **THEN** the mirrored addresses access the same BIOS contents as the primary range

#### Scenario: Other DRAM_CTRL bits are preserved
- **WHEN** software writes `1F801060h` and reads it back
- **THEN** the write is observed, including the refresh and waitstate bits outside the bank-size field

### Requirement: Accesses are width-aware
The bus SHALL support 8-, 16-, and 32-bit accesses. RAM, BIOS, and scratchpad SHALL return native-width values, and I/O accesses SHALL be dispatched to the owning device at the requested width.

#### Scenario: Native-width memory access
- **WHEN** 8-, 16-, and 32-bit values are written and read from RAM
- **THEN** each access returns the value for its width

#### Scenario: I/O width dispatch
- **WHEN** an I/O register is accessed at 8, 16, or 32 bits
- **THEN** the owning device receives an access of that width

### Requirement: MMIO partial writes follow bus rules
Partial-word writes to on-die MMIO SHALL ignore byte enables and latch the shifted source word. SBUS devices SHALL receive decomposed 16- or 8-bit transactions according to their configured bus width.

#### Scenario: Byte write to on-die MMIO
- **WHEN** a byte write targets an on-die 32-bit register
- **THEN** the register latches the shifted source word rather than only the addressed byte

#### Scenario: Wide write to a narrow SBUS device
- **WHEN** a 32-bit write targets a 16-bit SBUS device
- **THEN** the bus decomposes it into consecutive 16-bit transactions

### Requirement: Stores commit immediately
The bus SHALL apply every RAM and scratchpad store to its backing memory before the store completes, so any later read or device access observes the stored value. Cached and uncached stores SHALL behave identically in this respect.

#### Scenario: Read after store through another alias
- **WHEN** a store writes a value through KSEG1 and a read follows through KSEG0 to the same physical address
- **THEN** the read observes the stored value

#### Scenario: Store followed by device access
- **WHEN** a cached store to RAM is followed by an access to an I/O register
- **THEN** the I/O access is performed after the RAM store is visible

#### Scenario: Store followed by scratchpad read
- **WHEN** a store to the scratchpad is followed by a read of the same scratchpad address
- **THEN** the read observes the stored value

### Requirement: Unmapped accesses report bus errors
Unmapped physical reads and writes SHALL report a bus error to the CPU and SHALL NOT silently return fabricated data.

#### Scenario: Read from an unmapped region
- **WHEN** the CPU reads an unmapped physical address
- **THEN** the bus reports a bus error

#### Scenario: Write to an unmapped region
- **WHEN** the CPU writes an unmapped physical address
- **THEN** the bus reports a bus error
