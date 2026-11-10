# testing/cpu-harness Specification

## Purpose

Runs CPU-only PS-EXE tests against the emulator and reports pass or fail from TTY output without requiring GPU rendering or visual comparison.

## Requirements

### Requirement: Harness runs CPU-only tests
The harness SHALL run CPU tests from the `JaCzekanski-ps1-tests` submodule. It SHALL NOT require GPU, SPU, CD-ROM, MDEC, or GTE-arithmetic tests in this phase.

#### Scenario: Select CPU tests
- **WHEN** the harness runs the default test set
- **THEN** only tests under the CPU test area are selected

#### Scenario: GPU tests are excluded
- **WHEN** the test tree contains GPU tests
- **THEN** they are not executed by the default CPU harness

### Requirement: BIOS image is required
The harness SHALL require a user-provided BIOS image for the BIOS/TTY environment and SHALL fail with a clear error when the image is missing or invalid.

#### Scenario: Missing BIOS
- **WHEN** the harness starts without a BIOS path
- **THEN** it reports a missing-BIOS error and does not run tests

#### Scenario: Invalid BIOS
- **WHEN** the supplied BIOS image is the wrong size or format
- **THEN** it reports an invalid-BIOS error and does not run tests

### Requirement: PS-EXE tests are loaded
The harness SHALL load a PS-EXE header, copy its payload to the load address, and apply its entry point, global pointer, and stack pointer to the test environment.

#### Scenario: Load a PS-EXE
- **WHEN** a valid PS-EXE test is selected
- **THEN** its payload is present in emulated memory and execution begins at its entry point

#### Scenario: Invalid PS-EXE
- **WHEN** a selected file does not contain a valid PS-EXE header
- **THEN** the harness reports a load error for that test

### Requirement: TTY output is captured
The harness SHALL capture the test program's TTY output and detect when the test reports completion.

#### Scenario: Capture test output
- **WHEN** a test writes lines to the TTY
- **THEN** the harness records those lines in order

#### Scenario: Detect completion
- **WHEN** a test prints its completion marker
- **THEN** the harness stops that test's run and proceeds to result checking

### Requirement: Results are checked against expected output
The harness SHALL compare captured TTY output against the expected log for each test and report a pass only when the expected result lines match.

#### Scenario: Passing test
- **WHEN** every expected pass line is present and no failure line is present
- **THEN** the harness reports the test as passed

#### Scenario: Failing test
- **WHEN** an expected pass line is missing or a failure line is present
- **THEN** the harness reports the test as failed and shows the mismatch

### Requirement: Test runs have a timeout
The harness SHALL stop a test that exceeds a configured instruction or wall-clock budget and report it as timed out rather than hanging.

#### Scenario: Non-terminating test
- **WHEN** a test does not report completion within the configured budget
- **THEN** the harness stops it and reports a timeout

### Requirement: Aggregate exit status
The harness SHALL run one or more named CPU tests and EXIT successfully only when every selected test passes.

#### Scenario: All selected tests pass
- **WHEN** every selected test passes
- **THEN** the harness exits successfully and prints a summary

#### Scenario: Any selected test fails
- **WHEN** at least one selected test fails or times out
- **THEN** the harness exits with a failure status and names the failing tests
