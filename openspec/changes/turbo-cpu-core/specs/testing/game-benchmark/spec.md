# Spec Delta

## ADDED Requirements

### Requirement: Game benchmark attributes time by execution tier

The game benchmark SHALL optionally report wall time and emulated cycles for
each execution tier (JIT, scheduled block interpreter, and precise single-step),
emulated cycles fetched from RAM, BIOS ROM, and other regions, and wall time
spent in rasterization. Attribution SHALL be reporting only and SHALL NOT
change guest memory, device state, the presented fields, or the final snapshot.

#### Scenario: Attribution requested

- **WHEN** the game benchmark runs with execution-tier attribution enabled
- **THEN** it reports wall time, emulated cycles, and cycles per wall second for each execution tier and each fetch-region class

#### Scenario: JIT CPU throughput is derivable

- **WHEN** the attribution report includes JIT execution
- **THEN** JIT cycles divided by JIT wall time gives the CPU throughput used by the execution-core floor

#### Scenario: Raster time is separate

- **WHEN** the attributed run performs rasterization
- **THEN** rasterization wall time is reported separately from the JIT, block-interpreter, and precise tiers

#### Scenario: Attribution does not change the workload

- **WHEN** the same run is performed with and without attribution
- **THEN** both present the same number of fields, execute the same emulated cycles, and produce the same final snapshot

#### Scenario: Attribution omitted

- **WHEN** the attribution option is not supplied
- **THEN** the benchmark's existing output is unchanged
