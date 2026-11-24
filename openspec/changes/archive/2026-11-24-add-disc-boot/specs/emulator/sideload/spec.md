# Spec Delta

## ADDED Requirements

### Requirement: A mounted disc supplies the boot executable

When a disc is mounted and no host PS-EXE is supplied, the emulator SHALL boot
the BIOS to the sideload hook and load the disc's boot executable there. When a
host PS-EXE is also supplied, the host file SHALL take precedence. A disc whose
boot executable cannot be resolved SHALL fail with a diagnostic instead of
running the BIOS shell.

#### Scenario: Disc boot after the SCE logo

- **WHEN** the emulator is given a BIOS and a disc image with no host PS-EXE
- **THEN** the BIOS presents the boot frames to the sideload hook and the disc's executable starts at its entry point

#### Scenario: Host executable overrides the disc

- **WHEN** the emulator is given a BIOS, a disc image, and a host PS-EXE
- **THEN** the host PS-EXE is loaded at the hook and the disc's executable is not used

#### Scenario: Unresolvable disc

- **WHEN** the mounted disc has no readable boot executable
- **THEN** the emulator reports the failure and does not run the shell
