# testing/game-benchmark Specification

## Purpose

Provides a CLI-reproducible full-machine benchmark that boots real software,
drives controller input deterministically, and reports frame time so performance
changes can be compared on the same workload.

## Requirements

### Requirement: Game benchmark runs a full machine for a field budget

The benchmark SHALL accept a BIOS image, a disc image, and/or a PS-EXE, create a
machine in the same way the frontends do, and run until a requested number of
video fields have been presented. It SHALL report wall seconds, fields,
milliseconds per field, fields per second, emulated cycles, and cycles per
second.

#### Scenario: Disc workload
- **WHEN** the benchmark runs with a BIOS and disc image for a field budget
- **THEN** the machine boots the disc through the normal shell path and the report includes the achieved field rate and per-field wall time

#### Scenario: PS-EXE workload
- **WHEN** the benchmark runs with a BIOS and a PS-EXE
- **THEN** the executable is sideloaded at the normal hook and the benchmark reports the same metrics

#### Scenario: Field budget reached
- **WHEN** the requested number of fields has been presented
- **THEN** the run stops without executing additional fields and reports the measured totals

### Requirement: Game benchmark drives scripted controller input

The benchmark SHALL map button names and field numbers from the command line to
the machine's pad input for a short hold window. Input SHALL be sampled only
through the normal controller poll and SHALL NOT modify guest memory or device
state directly.

#### Scenario: Menu navigation
- **WHEN** the input script starts and cross presses are scheduled at named fields
- **THEN** the game observes the presses through the digital pad protocol and can navigate its menus

#### Scenario: No script
- **WHEN** no input script is supplied
- **THEN** the controller reports all buttons released

#### Scenario: Invalid script entry
- **WHEN** the input script names an unknown button or a non-numeric field
- **THEN** the benchmark reports the invalid entry and exits without running the machine

### Requirement: Game benchmark reports periodic speed buckets

The benchmark SHALL report throughput for each requested block of fields so a
slow loading section or gameplay scene is visible without external sampling.

#### Scenario: Report interval
- **WHEN** the benchmark is given a report interval
- **THEN** it prints milliseconds per field, fields per second, and cycles per second for each completed interval

#### Scenario: Report interval larger than the run
- **WHEN** the run ends before one interval completes
- **THEN** no partial bucket is printed and the final summary still reports the run totals

### Requirement: Game benchmark can snapshot the final frame

The benchmark SHALL optionally write the final display area as a PPM image so a
run can be checked for the expected scene without attaching a frontend.

#### Scenario: Snapshot requested
- **WHEN** the benchmark finishes with a snapshot path
- **THEN** it writes the active display rectangle as binary PPM and reports the image dimensions and final guest pc

#### Scenario: Snapshot omitted
- **WHEN** no snapshot path is supplied
- **THEN** the benchmark performs no image output
