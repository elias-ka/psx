# Spec Delta

## ADDED Requirements

### Requirement: A benchmark reports full-machine field throughput

The headless benchmark SHALL run a documented game workload through the normal
machine and scheduled path and SHALL report fields, milliseconds per field,
fields per second, emulated cycles, and cycles per second. The workload SHALL be
selectable from the CLI with a BIOS, disc or PS-EXE, a field budget, and a
scripted pad input.

#### Scenario: Game workload measured
- **WHEN** the benchmark runs the documented Crash Bandicoot (USA) workload for 9,000 fields
- **THEN** it reports the achieved per-field time and field rate for the whole run

#### Scenario: Baseline is comparable
- **WHEN** two builds run the same workload, field budget, and input script on the reference machine
- **THEN** both reports can be compared directly without external timing tools

### Requirement: Release build sustains the game field floor

A Release build SHALL sustain at least 180 NTSC fields per second on the
documented game workload over 9,000 fields on the reference machine. This is at
least 2.7 times the 60 Hz field rate and is measured with the headless
benchmark.

#### Scenario: Field floor meets the target
- **WHEN** the documented game workload runs on the reference machine with a Release build
- **THEN** the reported average is at least 180 fields per second

#### Scenario: Field floor is reportable
- **WHEN** the game benchmark finishes
- **THEN** it reports milliseconds per field and fields per second for the run
