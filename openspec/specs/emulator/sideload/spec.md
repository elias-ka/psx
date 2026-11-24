# emulator/sideload Specification

## Purpose

Defines how a PS-EXE program is started on `psx2` when a real BIOS image is
available, so kernel-dependent programs can run in the interactive frontend the
same way the test harness runs them.

## Requirements

### Requirement: PS-EXE sideload uses the supplied BIOS

When a BIOS image and a PS-EXE are both supplied, the emulator SHALL boot the
BIOS until its PS-EXE sideload hook, then load the PS-EXE and begin execution at
the header's entry point. When no BIOS image is supplied, the emulator SHALL load
the PS-EXE directly with no kernel, preserving the behavior needed by
self-contained ROMs.

#### Scenario: BIOS supplied

- **WHEN** the emulator is given a BIOS image and a PS-EXE
- **THEN** it runs the BIOS to the sideload hook before copying the PS-EXE into
  RAM and starting at its entry point

#### Scenario: No BIOS supplied

- **WHEN** the emulator is given only a PS-EXE
- **THEN** it loads the PS-EXE directly and starts at its entry point without
  executing BIOS code

#### Scenario: BIOS does not reach the hook

- **WHEN** a supplied BIOS does not reach the sideload hook within the boot
  budget
- **THEN** the emulator reports the boot failure and does not execute the PS-EXE

### Requirement: Windowed sideload presents the boot phase

When the emulator runs with a window, it SHALL present completed fields while the
BIOS boots to the sideload hook, so the window does not freeze or stay blank
until the PS-EXE starts.

#### Scenario: Boot then sideload in a window

- **WHEN** the windowed emulator boots the BIOS and later sideloads a PS-EXE
- **THEN** fields completed during the boot are presented as they occur and the
  window continues presenting after the PS-EXE starts

### Requirement: Scheduled boot observes the sideload hook

The scheduled run used to boot the BIOS SHALL stop before executing the
instruction at the PS-EXE sideload hook, so the handoff runs at the same point
as precise stepping.

#### Scenario: Scheduled boot stops at the hook

- **WHEN** a supplied BIOS is run with the scheduled path and reaches the sideload hook
- **THEN** the run stops before executing the hook instruction and the PS-EXE is loaded at its entry point

#### Scenario: Hook is not reached

- **WHEN** the scheduled boot does not reach the sideload hook within the boot budget
- **THEN** the emulator reports the boot failure and does not execute the PS-EXE

#### Scenario: Sideloaded code is visible

- **WHEN** the PS-EXE is copied into RAM at the hook
- **THEN** no cached block from before the copy is reused for the loaded code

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
