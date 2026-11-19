# platform/build-config Specification

## Purpose

Defines the build contract for the emulator binaries: that a Release
configuration actually enables the optimizer and disables debug invariants, and
that the resulting binary reaches a throughput floor suitable for real-time
emulation.

## Requirements

### Requirement: Release builds enable the optimizer and define NDEBUG

Every Release build of the emulator SHALL compile with an optimization flag and
with `NDEBUG` defined. This SHALL come from the project configuration rather
than from whatever flags happen to be in a build tree's cache.

#### Scenario: Release compile commands are optimized
- **WHEN** the project is configured with the Release preset
- **THEN** every emulator translation unit is compiled with an optimization flag and with `NDEBUG` defined

#### Scenario: A stale cache does not disable optimization
- **WHEN** a build tree whose cache has lost its `CMAKE_*_FLAGS_RELEASE` values is reconfigured with the preset
- **THEN** the Release optimization flags are restored without deleting the tree by hand

### Requirement: A Release build sustains real-time emulation

A Release build SHALL sustain at least one second of emulated time per second of
wall time on the project's reference machine, measured on the documented
headless workload. The measurement SHALL be reproducible from the CLI.

#### Scenario: Headless throughput meets the floor
- **WHEN** the throughput workload runs on the reference machine with a Release build
- **THEN** the reported rate is at least 34 million emulated cycles per second

#### Scenario: Throughput is reportable
- **WHEN** the audio harness finishes a run
- **THEN** it reports emulated seconds per wall second for the run
