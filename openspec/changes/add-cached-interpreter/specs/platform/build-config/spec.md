# Spec Delta

## ADDED Requirements

### Requirement: A benchmark reports interpreter throughput

The project SHALL provide a CLI-reproducible headless benchmark that reports
emulated cycles per wall second for a documented workload. On the reference
machine, the scheduled block path SHALL reach at least 1.25 times the throughput
of the precise single-step path on that workload.

#### Scenario: Benchmark reports throughput

- **WHEN** the benchmark runs the documented workload with a Release build
- **THEN** it reports emulated cycles, wall seconds, and the resulting rate

#### Scenario: Block path meets the ratio floor

- **WHEN** the reference machine runs the documented workload through the scheduled block path and the precise path
- **THEN** the reported scheduled-path rate is at least 1.25 times the precise-path rate

#### Scenario: Measurement is reproducible from the CLI

- **WHEN** a developer runs the documented benchmark command twice on an idle reference machine
- **THEN** both runs report rates within the documented tolerance for the workload
