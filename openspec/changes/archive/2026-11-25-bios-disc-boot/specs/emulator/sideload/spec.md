# Spec Delta

## MODIFIED Requirements

### Requirement: PS-EXE sideload uses the supplied BIOS

When a BIOS image and a host PS-EXE are both supplied, the emulator SHALL boot
the BIOS until its PS-EXE sideload hook, then load the host PS-EXE and begin
execution at the header's entry point. When no BIOS image is supplied, the
emulator SHALL load the host PS-EXE directly with no kernel, preserving the
behavior needed by self-contained ROMs.

#### Scenario: BIOS supplied

- **WHEN** the emulator is given a BIOS image and a host PS-EXE
- **THEN** it runs the BIOS to the sideload hook before copying the host PS-EXE
  into RAM and starting at its entry point

#### Scenario: No BIOS supplied

- **WHEN** the emulator is given only a host PS-EXE
- **THEN** it loads the host PS-EXE directly and starts at its entry point
  without executing BIOS code

#### Scenario: BIOS does not reach the hook

- **WHEN** a supplied BIOS does not reach the sideload hook within the boot
  budget
- **THEN** the emulator reports the boot failure and does not execute the host
  PS-EXE

## REMOVED Requirements

### Requirement: A mounted disc supplies the boot executable

**Reason**: Disc games now boot through the real BIOS shell. The sideload hook
is reserved for a host PS-EXE and test programs.

**Migration**: Omit `--exe` and supply a BIOS with the disc; the BIOS loads the
disc's boot executable. Use `--exe` only when a host executable should override
the disc.
