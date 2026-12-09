# Spec Delta

## ADDED Requirements

### Requirement: Sideload beyond the active mirror window fails safely

When the guest window is active, a PS-EXE whose load range extends beyond the
active RAM mirror window SHALL be rejected as a load failure. The host process
SHALL NOT terminate, and no partial copy of the program SHALL be applied.

#### Scenario: Load beyond the mirror window

- **WHEN** a PS-EXE load address and size extend past the end of the RAM mirror window selected by DRAM_CTRL
- **THEN** the load reports failure, the host process continues running, and guest RAM at the load range is unchanged

#### Scenario: Load inside the mirror window

- **WHEN** a PS-EXE load range fits within the active RAM mirror window
- **THEN** the program is copied into RAM and execution begins at its entry point as before

#### Scenario: Load with the checked path

- **WHEN** the guest window is not active and a PS-EXE load range fits in physical RAM
- **THEN** the load behaves as before, independent of the mirror window setting
