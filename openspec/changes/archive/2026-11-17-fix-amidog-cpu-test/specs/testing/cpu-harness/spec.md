# Spec Delta

## MODIFIED Requirements

### Requirement: Harness runs CPU-only tests
The harness SHALL run CPU tests from the `JaCzekanski-ps1-tests` submodule and BIOS-dependent CPU conformance programs from the amidog test set. It SHALL NOT require GPU, SPU, CD-ROM, MDEC, or GTE-arithmetic tests in this phase.

#### Scenario: Select CPU tests
- **WHEN** the harness runs the default test set
- **THEN** only tests under the CPU test area are selected

#### Scenario: GPU tests are excluded
- **WHEN** the test tree contains GPU tests
- **THEN** they are not executed by the default CPU harness

#### Scenario: BIOS-dependent test program
- **WHEN** a selected test program requires the BIOS kernel, such as the amidog CPU test
- **THEN** the harness boots the BIOS before loading the program and captures its output the same way as the other CPU tests

### Requirement: TTY output is captured
The harness SHALL capture the test program's TTY output and detect when the test reports completion, using a completion marker declared by the test entry.

#### Scenario: Capture test output
- **WHEN** a test writes lines to the TTY
- **THEN** the harness records those lines in order

#### Scenario: Detect completion
- **WHEN** a test prints the completion marker declared for it
- **THEN** the harness stops that test's run and proceeds to result checking

#### Scenario: Test with its own marker
- **WHEN** a test reports completion with a marker other than the default
- **THEN** the harness stops at that marker instead of running to the instruction budget

### Requirement: Results are checked against expected output
The harness SHALL compare captured TTY output against the expected log for each test and report a pass only when every required line is present and no forbidden line is present.

#### Scenario: Passing test
- **WHEN** every required line is present and no forbidden line is present
- **THEN** the harness reports the test as passed

#### Scenario: Failing test
- **WHEN** a required line is missing or a forbidden line is present
- **THEN** the harness reports the test as failed and shows the mismatch

#### Scenario: Forbidden output
- **WHEN** an expected-log line is marked as forbidden
- **THEN** the harness fails the test if that text appears anywhere in the captured output

### Requirement: Test runs have a timeout
The harness SHALL stop a test that exceeds a configured instruction or wall-clock budget and report it as timed out rather than hanging.

#### Scenario: Non-terminating test
- **WHEN** a test does not report completion within the configured budget
- **THEN** the harness stops it and reports a timeout

#### Scenario: Output volume does not consume emulated progress
- **WHEN** a test writes much more output than another test with the same budget
- **THEN** the number of emulated instructions it can execute before the budget expires is not reduced by the volume of captured output
