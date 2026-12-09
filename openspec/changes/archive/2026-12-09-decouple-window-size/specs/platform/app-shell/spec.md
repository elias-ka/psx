# Spec Delta

## ADDED Requirements

### Requirement: A window size request resizes the window once

Choosing a window size, or giving `--scale` for a run, SHALL resize the window to that many whole multiples of the current base image (0 = the largest multiple that fits the primary display). The choice SHALL NOT be stored as a setting that later resizes the window again.

#### Scenario: Menu size takes effect immediately
- **WHEN** the user chooses a 3x window size while a game runs
- **THEN** the window resizes to three times the current base image without restarting the game

#### Scenario: A later settings change does not resize again
- **WHEN** the user has chosen a window size and then changes another setting such as volume
- **THEN** the window keeps the size the user left it at

#### Scenario: Dragging after a size request is kept
- **WHEN** the user drags the window to a new size after choosing a window size
- **THEN** the dragged size stands and is the size remembered for the next run

## MODIFIED Requirements

### Requirement: Settings persist beside the executable

The application SHALL store its settings in `psx.ini` in the directory containing the executable, and a later run SHALL start with the stored paths, recent media, video, window geometry, audio, emulation, and memory-card settings.

#### Scenario: A path survives a restart

- **WHEN** the user selects a BIOS and closes the application
- **THEN** the next run shows that BIOS path in the launcher

#### Scenario: Recent media is listed

- **WHEN** two different discs have been booted
- **THEN** the launcher lists both under recent media

#### Scenario: A damaged file keeps the run usable

- **WHEN** `psx.ini` contains a key with an unparseable value
- **THEN** the default is used for that key, the run continues, and the problem is reported

#### Scenario: A window geometry survives a restart

- **WHEN** the user moves or resizes the window and closes the application
- **THEN** the next run opens the window at that position and size

### Requirement: Command-line options override the settings file

Defaults SHALL be overridden by `psx.ini`, and `psx.ini` SHALL be overridden by explicit command-line options. An explicit `--scale` SHALL override saved window geometry for that run.

#### Scenario: Scale from both sources

- **WHEN** `psx.ini` sets a window scale of 3 and the application is given `--scale 2`
- **THEN** the window uses scale 2

#### Scenario: Settings file only

- **WHEN** `psx.ini` sets a window scale of 3, has no saved window geometry, and no scale option is given
- **THEN** the window opens at scale 3

#### Scenario: Command-line scale overrides saved geometry

- **WHEN** `psx.ini` holds saved window geometry and the application is given `--scale 2`
- **THEN** the window opens at two times the base image instead of the saved size

### Requirement: Settings apply live or at the next boot

Settings the running machine depends on SHALL be stored immediately and marked as requiring a restart; presentation settings SHALL take effect immediately. Applying a presentation setting SHALL NOT resize or move the window; a window size choice is a one-time resize, not a setting.

#### Scenario: A presentation setting is immediate

- **WHEN** the user toggles fullscreen or volume while a game runs
- **THEN** the change is visible without restarting the game

#### Scenario: A boot-time setting waits

- **WHEN** the user changes region, JIT, fastmem, cache, or a memory-card slot while a game runs
- **THEN** the running game is unaffected and the change applies at the next boot
