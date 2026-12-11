# emulator/disc-boot Specification

## Purpose

Defines how a mounted disc image starts a game on `SlopStation`: the real BIOS runs
through its normal boot sequence and loads the disc's boot executable through
the emulated CD-ROM.

## Requirements

### Requirement: A mounted disc boots through the BIOS shell

When a BIOS image and a disc image are supplied without a host PS-EXE, the
emulator SHALL run the BIOS from reset through its normal shell boot. The BIOS
SHALL initialize the CD-ROM subsystem, read the disc's `SYSTEM.CNF`, load the
boot executable from the mounted image, and transfer control to it. The host
SHALL NOT stop the BIOS at the shell entry or copy the disc's boot executable
into RAM for this path.

#### Scenario: Disc game starts from the BIOS

- **WHEN** the emulator is given a BIOS and a disc image whose boot executable exists
- **THEN** the BIOS runs its boot sequence, initializes the CD-ROM, loads the executable through the emulated drive, and the game begins executing

#### Scenario: Host does not preload the disc executable

- **WHEN** a disc image is mounted without a host `--exe`
- **THEN** no host-side copy of the disc's boot executable is written to RAM before the BIOS loads it

### Requirement: A host PS-EXE overrides the disc boot

When a BIOS, a disc image, and a host PS-EXE are supplied, the emulator SHALL
boot the BIOS to the PS-EXE sideload hook and load the host executable there.
The disc's boot executable SHALL NOT be started by the BIOS.

#### Scenario: Host executable wins

- **WHEN** the emulator is given a BIOS, a disc image, and a host `--exe`
- **THEN** the host executable is loaded at the sideload hook and the disc's boot executable is not used

### Requirement: Disc boot requires a BIOS image

A mounted disc SHALL be booted only with a BIOS image. When a disc is supplied
without a BIOS, the emulator SHALL report that a BIOS is required and SHALL NOT
host-load the disc's boot executable.

#### Scenario: Disc without a BIOS

- **WHEN** the emulator is given a disc image and no BIOS image
- **THEN** it reports that disc boot requires a BIOS and does not start the disc executable

### Requirement: The BIOS boot frames remain visible

The frontend SHALL present completed fields from reset while the BIOS boots,
initializes the CD-ROM, and loads the disc executable, so the window does not
freeze or stay blank until the game starts.

#### Scenario: Windowed disc boot

- **WHEN** the windowed emulator boots a disc through the BIOS
- **THEN** fields completed during the BIOS boot are presented as they occur and presentation continues when the game starts

### Requirement: The guest reads the disc through the CD-ROM device

The BIOS shell's `SYSTEM.CNF` and boot-executable reads SHALL be served by the
emulated CD-ROM from the mounted image. The host SHALL NOT resolve or read the
disc filesystem on behalf of the guest during a BIOS disc boot.

#### Scenario: Shell file read

- **WHEN** the BIOS shell opens and reads `SYSTEM.CNF`
- **THEN** the data comes from the emulated CD-ROM drive reading the mounted image
