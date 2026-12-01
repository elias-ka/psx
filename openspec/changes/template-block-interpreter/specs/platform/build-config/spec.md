# Spec Delta

## ADDED Requirements

### Requirement: The benchmark measures interpreter specialization against a paired baseline

The headless benchmark SHALL compare the scheduled block path against an
interleaved pre-change baseline built from the same source tree, on the same
host and in the same session. The reported specialization gain SHALL use the
median of at least five alternating baseline and candidate runs and SHALL
include the observed spread.

#### Scenario: Paired interpreter gain is measured

- **WHEN** the reference machine runs the documented ALU workload through the scheduled block path with alternating baseline and candidate binaries
- **THEN** the reported median candidate rate is at least 1.12 times the median baseline rate

#### Scenario: Measurement records the absolute rate

- **WHEN** the paired measurement finishes
- **THEN** the report includes the absolute candidate and baseline cycles per second, the run count, and the minimum and maximum observed rates

#### Scenario: Existing absolute floor still holds

- **WHEN** the paired measurement finishes
- **THEN** the candidate scheduled-path rate is still at least 75 million emulated cycles per second on the reference machine

### Requirement: Interpreter specialization stays within a compile-time budget

A clean Release rebuild of the emulator core SHALL NOT increase by more than 10
percent, measured as the median of three builds before and after the change on
the same host. The specialized path SHALL add a fixed, bounded number of
template instantiations and SHALL NOT add a template instantiation per opcode.

#### Scenario: Core rebuild time stays bounded

- **WHEN** the emulator core is rebuilt cleanly three times before and three times after the change on the same host
- **THEN** the median post-change rebuild time is at most 1.10 times the median pre-change rebuild time

#### Scenario: Instantiation set is fixed

- **WHEN** the changed translation unit is compiled
- **THEN** it instantiates only the documented load width/sign classes, store width classes, and block-runner variants, with no per-opcode template family
