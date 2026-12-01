# Spec Delta

## RENAMED Requirements

- FROM: `### Requirement: A benchmark reports interpreter throughput`
- TO: `### Requirement: A benchmark reports execution-core throughput`

## MODIFIED Requirements

### Requirement: A benchmark reports execution-core throughput

The project SHALL provide a CLI-reproducible headless benchmark reporting
emulated cycles per wall second for the precise, scheduled block, and JIT paths.
The scheduled block path SHALL reach at least 75 million cycles per second and
the JIT path at least 350 million on the documented ALU workload. The game
benchmark SHALL report execution-core throughput separately from raster time at
no less than 1.15x the pre-change baseline recorded in the design.

#### Scenario: Benchmark reports throughput

- **WHEN** the benchmark runs the documented workload with a Release build
- **THEN** it reports emulated cycles, wall seconds, and the resulting rate for the precise, scheduled block, and JIT paths

#### Scenario: Block path meets its floor

- **WHEN** the reference machine runs the documented ALU workload through the scheduled block path
- **THEN** the reported rate is at least 75 million emulated cycles per second

#### Scenario: JIT path meets its floor

- **WHEN** the reference machine runs the documented ALU workload through the JIT path
- **THEN** the reported rate is at least 350 million emulated cycles per second

#### Scenario: Game CPU meets its floor

- **WHEN** the reference machine runs the documented game workload with execution-tier attribution
- **THEN** the reported execution-core cycles per wall second are at least 1.15x the pre-change baseline

#### Scenario: Block path meets the ratio floor

- **WHEN** the reference machine runs the documented workload through the scheduled block path and the precise path
- **THEN** the reported scheduled-path rate is at least 1.25 times the precise-path rate

#### Scenario: Measurement is reproducible from the CLI

- **WHEN** a developer runs the documented benchmark command twice on an idle reference machine
- **THEN** both runs report rates within the documented tolerance for the workload
