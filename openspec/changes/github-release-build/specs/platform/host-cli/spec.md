# Spec Delta

## ADDED Requirements

### Requirement: The binaries report their version

`psx` and `psx_cli` SHALL accept `--version`, print the version they were built
from on one line, and exit zero without opening a window, loading media, or
reading the settings file. A build with no release version assigned SHALL print
a value that identifies it as a development build.

#### Scenario: The windowed application reports its version

- **WHEN** `psx --version` runs
- **THEN** it prints one version line and exits zero without opening a window

#### Scenario: The headless emulator reports its version

- **WHEN** `psx_cli --version` runs
- **THEN** it prints the same version as `psx --version` and exits zero without loading a BIOS or disc

#### Scenario: A packaged build reports its tag

- **WHEN** a release build made from tag `v0.1.0` is asked for its version
- **THEN** it prints `0.1.0`

#### Scenario: A local build identifies as development

- **WHEN** a build configured without an explicit release version is asked for its version
- **THEN** the printed value marks it as a development build rather than claiming a release version

#### Scenario: Help names the version option

- **WHEN** either executable is given `--help`
- **THEN** the usage text lists `--version` among its options

#### Scenario: Version does not disturb the settings file

- **WHEN** `psx --version` runs in a directory containing `psx.ini`
- **THEN** the file is left unchanged
