# Spec Delta

## MODIFIED Requirements

### Requirement: The application starts in a launcher state

The windowed application SHALL open a window in a launcher state when started
with no media path, and in that state SHALL run no emulated machine and SHALL
show the BIOS, disc, and executable it would boot.

#### Scenario: Started with no arguments

- **WHEN** the windowed application is started with no arguments
- **THEN** a window opens showing the launcher with no emulated machine running

#### Scenario: Started with a disc path

- **WHEN** the windowed application is given a disc path on the command line
- **THEN** it boots that disc without showing the launcher first

#### Scenario: Launcher window title

- **WHEN** the application is in the launcher state
- **THEN** the window title is `psx <version>`

## ADDED Requirements

### Requirement: The running window title carries the version

While a game runs, the window title SHALL be `psx <version> | <game title>`,
and the optional frame-rate readout SHALL follow the title instead of replacing
it. Returning to the launcher SHALL restore the title `psx <version>`.

#### Scenario: A running game shows the version first

- **WHEN** a disc boots
- **THEN** the window title starts with `psx <version>` followed by the game title

#### Scenario: The frame readout keeps the title intact

- **WHEN** the frame-rate readout is enabled while a game runs
- **THEN** the title still begins with `psx <version> | <game title>` and appends the frame and audio numbers

#### Scenario: Returning to the launcher drops the game title

- **WHEN** the user returns to the launcher
- **THEN** the window title is `psx <version>` again
