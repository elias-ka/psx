# Spec Delta

## ADDED Requirements

### Requirement: The windowed application starts without media

The windowed application SHALL accept a command line that names no BIOS, disc,
or executable and SHALL open its launcher instead of reporting missing paths and
exiting. The headless command-line emulator SHALL keep requiring a runnable
source.

#### Scenario: The application opens the launcher

- **WHEN** the windowed application is started with no arguments
- **THEN** it opens the launcher window and exits zero when that window is closed

#### Scenario: The CLI still requires a source

- **WHEN** the headless emulator is given no BIOS, disc, or executable path
- **THEN** it reports the missing source and exits non-zero

#### Scenario: Help is unchanged

- **WHEN** either executable is given `--help`
- **THEN** it prints usage and exits zero without opening a window or emulating
