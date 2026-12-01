# Spec Delta

## REMOVED Requirements

### Requirement: The build requires only the third-party packages the emulator uses

**Reason**: spdlog is now a deliberate dependency for logging and bundles
`{fmt}` for formatting; the old rule forbade any formatting or logging package.

**Migration**: Use the replacement requirement below. The build fetches SDL3,
spdlog, and asmjit, and uses the vendored stb headers; adding another formatting
or logging package still requires its own change.

## ADDED Requirements

### Requirement: The build fetches the third-party packages it uses

The build SHALL fetch SDL3, spdlog, and asmjit through the project's package
manager, and SHALL use the vendored stb headers. It SHALL NOT fetch another
formatting or logging package.

#### Scenario: A clean configure fetches the declared packages

- **WHEN** the project is configured with an empty package cache
- **THEN** it fetches SDL3, spdlog, and asmjit and no other formatting or logging package

#### Scenario: Missing SDL disables only the windowed application

- **WHEN** the windowed application is disabled at configure time
- **THEN** the core library, its logging, and the headless command-line executable still build
