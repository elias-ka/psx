# platform/host-cli Specification

## Purpose

Defines how the v2 command-line entry points (the emulator, the benchmark, and
the test runners) parse options, so malformed input fails with a diagnostic
instead of being silently coerced into a value.

## ADDED Requirements

### Requirement: Numeric option values are complete and in range

A numeric option SHALL accept only a complete base-10 token of the option's
value type and documented range. It SHALL reject a token with trailing
characters, a leading sign on an unsigned option, surrounding whitespace, an
empty value, or an out-of-range value. On rejection the process SHALL print a
diagnostic and exit with a non-zero status without starting the workload.

#### Scenario: Trailing characters are rejected
- **WHEN** the emulator or a test runner is given `--budget 1000x`
- **THEN** it reports an invalid value and exits non-zero without running a test

#### Scenario: A negative unsigned value is rejected
- **WHEN** a runner is given `--budget -1`
- **THEN** it reports an invalid value and exits non-zero instead of wrapping the value

#### Scenario: An out-of-range value is rejected
- **WHEN** the emulator is given `--scale 9`
- **THEN** it reports an invalid scale and exits non-zero

#### Scenario: A valid value is accepted
- **WHEN** the emulator is given `--scale 2`
- **THEN** it starts with window scale 2

### Requirement: Missing values, unknown options, and help are diagnosed

An option that requires a value SHALL fail when no following argument exists.
An unknown option SHALL fail with a diagnostic. `--help` or `-h` SHALL print
usage and exit successfully without starting the workload.

#### Scenario: A missing value is rejected
- **WHEN** a runner is given `--manifest` as the final argument
- **THEN** it reports the missing value and exits non-zero

#### Scenario: An unknown option is rejected
- **WHEN** a runner is given `--bogus`
- **THEN** it prints the unknown option and exits non-zero

#### Scenario: Help exits successfully
- **WHEN** a v2 executable is given `--help`
- **THEN** it prints usage and exits zero without emulating or loading a ROM
