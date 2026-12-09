# Spec Delta

## MODIFIED Requirements

### Requirement: Settings persist beside the executable

The application SHALL store its settings in `psx.ini` in the directory
containing the executable, and a later run SHALL start with the stored paths,
recent media, video, audio, emulation, and memory-card settings.

#### Scenario: A path survives a restart

- **WHEN** the user selects a BIOS and closes the application
- **THEN** the next run shows that BIOS path in the launcher

#### Scenario: Recent media is listed

- **WHEN** two different discs have been booted
- **THEN** the launcher lists both under recent media

#### Scenario: A damaged file keeps the run usable

- **WHEN** `psx.ini` contains a key with an unparseable value
- **THEN** the default is used for that key, the run continues, and the problem is reported

#### Scenario: Presentation sync survives a restart

- **WHEN** the user disables presentation sync and closes the application
- **THEN** the next run starts with presentation sync still disabled

### Requirement: Settings apply live or at the next boot

Settings the running machine depends on SHALL be stored immediately and marked
as requiring a restart; presentation settings SHALL take effect immediately.

#### Scenario: A presentation setting is immediate

- **WHEN** the user toggles fullscreen, window scale, or volume while a game runs
- **THEN** the change is visible without restarting the game

#### Scenario: A presentation sync toggle is immediate

- **WHEN** the user toggles presentation sync while a game runs
- **THEN** the change takes effect for the next presented frame without restarting the game

#### Scenario: A boot-time setting waits

- **WHEN** the user changes region, JIT, fastmem, cache, or a memory-card slot while a game runs
- **THEN** the running game is unaffected and the change applies at the next boot
