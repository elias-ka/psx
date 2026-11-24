# Spec Delta

## ADDED Requirements

### Requirement: The boot executable is read from the ISO9660 volume

The disc layer SHALL locate the boot executable named by `SYSTEM.CNF` in the
mounted image and return its bytes. The lookup SHALL accept a `cdrom:` prefix,
`\` or `/` separators, any letter case, and the `;1` version suffix; SHALL read
the 2048-byte user window of Mode 1 and Mode 2 sectors and plain ISO sectors;
and SHALL copy only that executable.

#### Scenario: Standard volume

- **WHEN** a volume's `SYSTEM.CNF` contains `BOOT = cdrom:\SLUS_000.67;1` and that file exists
- **THEN** the lookup returns the file's bytes and name

#### Scenario: Path and case normalization

- **WHEN** the `BOOT` line uses lowercase, forward slashes, or a subdirectory
- **THEN** the lookup finds the same executable as the canonical uppercase path

#### Scenario: Missing configuration

- **WHEN** the volume has no `SYSTEM.CNF` or no `BOOT` line
- **THEN** the lookup fails with a diagnostic and returns no executable

#### Scenario: Missing executable

- **WHEN** the `BOOT` line names a file the volume does not contain
- **THEN** the lookup fails with a diagnostic and returns no executable

#### Scenario: Plain ISO image

- **WHEN** the image is a 2048-byte ISO with a standard volume
- **THEN** the lookup returns the same executable it would from a 2352-byte image
