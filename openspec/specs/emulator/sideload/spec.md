# emulator/sideload Specification

## Purpose

Defines how a PS-EXE program is started on `SlopStation` when a real BIOS image is
available, so kernel-dependent programs can run in the interactive frontend the
same way the test harness runs them.

## Requirements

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


