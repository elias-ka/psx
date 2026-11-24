# Spec Delta

## MODIFIED Requirements

### Requirement: Test runs have a timeout
The harness SHALL stop a test that exceeds a configured emulated-cycle, instruction, or wall-clock budget and report it as timed out rather than hanging.

#### Scenario: Non-terminating test
- **WHEN** a test does not report completion within the configured budget
- **THEN** the harness stops it and reports a timeout

#### Scenario: Output volume does not consume emulated progress
- **WHEN** a test writes much more output than another test with the same budget
- **THEN** the number of emulated cycles or instructions it can execute before the budget expires is not reduced by the volume of captured output

## ADDED Requirements

### Requirement: Scheduled runs preserve TTY observation

The harness SHALL execute selected tests through the scheduled machine path and
SHALL stop at each registered TTY observation PC so captured output is the same
as with precise stepping.

#### Scenario: TTY output on the scheduled path

- **WHEN** a test running on the scheduled path writes a line to the TTY
- **THEN** the harness records the line in order before the next CPU block executes

#### Scenario: Completion marker on the scheduled path

- **WHEN** a scheduled run reaches the completion marker for a test
- **THEN** the harness stops that test and proceeds to result checking
