# Spec Delta

## MODIFIED Requirements

### Requirement: The layer does not affect normal runs

The debug state layer SHALL be passive when no debug front-end requests state.
It SHALL NOT add per-instruction work, change device timing, or alter emulated
behavior.

#### Scenario: A normal run is unchanged

- **WHEN** psx runs without a debug client
- **THEN** CPU and device behavior matches a run without the debug state layer

#### Scenario: State reads do not advance time

- **WHEN** a client reads state while the machine is halted
- **THEN** the cycle count and every device clock are unchanged
