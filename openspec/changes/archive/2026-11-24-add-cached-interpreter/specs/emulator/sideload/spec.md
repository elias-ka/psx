# Spec Delta

## ADDED Requirements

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
