# Spec Delta

## ADDED Requirements

### Requirement: The emulator executables are named for their role

The windowed application SHALL be built as `psx` and the headless command-line
emulator SHALL be built as `psx_cli`. Auxiliary executables (tests, benchmark,
debug client) SHALL keep the `psx_` prefix.

#### Scenario: The windowed binary is the plain name

- **WHEN** the project is configured with the SDL application enabled and built
- **THEN** the runtime output contains the windowed application as `psx` and no binary named `psx_sdl`

#### Scenario: The headless binary says what it is

- **WHEN** the project is built
- **THEN** the headless emulator is available as `psx_cli` and still runs without a window

#### Scenario: Auxiliary executables keep their names

- **WHEN** the test, benchmark, and debug-client targets are built
- **THEN** they are still named `psx_test`, `psx_test_cpu`, `psx_test_peterlemon`, `psx_bench`, and `psx_dbg`

#### Scenario: Help names the running program

- **WHEN** either emulator binary is given `--help`
- **THEN** the usage line names that binary and lists only its own options

#### Scenario: The build presets use the new names

- **WHEN** the project is built through the configured presets
- **THEN** the preset target list names `psx` and `psx_cli` and no longer names `psx_sdl`
