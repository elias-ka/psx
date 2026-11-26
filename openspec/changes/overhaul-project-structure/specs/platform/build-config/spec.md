# Spec Delta

## ADDED Requirements

### Requirement: The emulator is built from a core library and peer frontends

The build SHALL produce exactly one emulator implementation. The core library
SHALL link without SDL3. The command-line executable SHALL run headless
without the windowed application, and the windowed application SHALL run
directly without the command line. Neither frontend SHALL start the other.
Every executable SHALL be written to the documented runtime output directory.

#### Scenario: The core links without SDL
- **WHEN** a tool or test executable links only the core library
- **THEN** it builds and runs without an SDL3 dependency

#### Scenario: A headless run needs no window
- **WHEN** the command-line executable runs a game headless
- **THEN** it emulates without opening a window and without the windowed application in its process tree

#### Scenario: A windowed run needs no command line
- **WHEN** the windowed application is started with a disc path
- **THEN** it opens the window and emulates in its own process

#### Scenario: No second emulator is built
- **WHEN** the project is configured and built
- **THEN** it produces only the one emulator and its auxiliary executables

#### Scenario: Executables share one output directory
- **WHEN** any executable target is built
- **THEN** the binary is written to the documented runtime output directory

### Requirement: The build requires only the third-party packages the emulator uses

The build SHALL fetch SDL3 and SHALL use the vendored stb headers. It SHALL
NOT fetch, build, or link a formatting or logging package.

#### Scenario: A clean configure fetches no formatter
- **WHEN** the project is configured with an empty package cache
- **THEN** no formatting or logging package is fetched

#### Scenario: Missing SDL disables only the windowed application
- **WHEN** the windowed application is disabled at configure time
- **THEN** the core library and the headless command-line executable still build
