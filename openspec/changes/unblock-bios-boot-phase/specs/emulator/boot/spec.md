# Spec Delta

## Purpose

Defines how far the PlayStation BIOS boot sequence must progress without a disc,
and requires boot-phase waits to complete through modeled device behavior rather
than wall-clock timing or shell-specific bypasses.

## ADDED Requirements

### Requirement: BIOS boot advances past the SONY logo

When the machine boots the SCPH1001 BIOS with no disc inserted, it SHALL advance
from the SONY-logo phase to the SCE-logo phase within a bounded number of
emulated frames.

#### Scenario: SCE logo replaces the SONY logo
- **WHEN** the BIOS boots without a disc and runs for the bounded boot duration
- **THEN** the visible VRAM contains the SCE-logo phase instead of the SONY logo

#### Scenario: The shell keeps presenting frames
- **WHEN** the boot has reached the SCE-logo phase
- **THEN** the VSync frame counter continues to advance and the shell periodically updates the display start

### Requirement: Boot waits complete through device state

Each device wait that gates a boot-phase transition SHALL be satisfied by the
modeled device returning values and events consistent with `ps1_docs`, not by
detecting and skipping shell code paths.

#### Scenario: Gated phase wait completes
- **WHEN** the shell polls or waits on a device before advancing a boot phase
- **THEN** the modeled device reports the documented state that lets the wait complete

#### Scenario: No shell-specific bypass
- **WHEN** the boot progresses to the SCE-logo phase
- **THEN** the transition results from emulated device behavior available to any BIOS or game, without patching BIOS code or special-casing an address

### Requirement: Boot progress does not depend on wall-clock speed

Boot-phase progression SHALL depend only on emulated time and device state, so a
faster or slower host reaches the same phase after the same emulated frames.

#### Scenario: Pacing does not change the phase sequence
- **WHEN** the same BIOS runs unthrottled and throttled
- **THEN** both runs present the SONY logo followed by the SCE logo in the same order
