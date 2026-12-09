# Spec Delta

## ADDED Requirements

### Requirement: CI builds treat compiler warnings as errors

When `PSX_WERROR` is enabled, every emulator translation unit SHALL be
compiled with warnings-as-errors (`/WX` on MSVC, `-Werror` on Clang/GCC) in
addition to the existing warning set. The release preset SHALL enable it by
default so a warning introduced by a change fails the build instead of
passing silently.

#### Scenario: A warning fails a CI build

- **WHEN** the project is configured with the Release preset and a translation unit emits a warning from the enabled warning set
- **THEN** compilation of that target fails

#### Scenario: Local builds can opt out

- **WHEN** a developer configures with `-DPSX_WERROR=OFF`
- **THEN** the same warning is reported but does not fail the build

### Requirement: The debug-state schema freshness check runs in the test suite

The generated debug-state schema SHALL be verified as part of `ctest`: the
suite SHALL regenerate the schema to a temporary file and fail when the
committed `debug_state_schema.inc` differs from the generated output.

#### Scenario: A stale schema fails ctest

- **WHEN** a device struct field is added or renamed without regenerating `debug_state_schema.inc` and `ctest -R psx` runs
- **THEN** the schema check test fails and names the stale generated file

#### Scenario: A fresh schema passes ctest

- **WHEN** `debug_state_schema.inc` matches the generator output for the current structs
- **THEN** the schema check test passes
