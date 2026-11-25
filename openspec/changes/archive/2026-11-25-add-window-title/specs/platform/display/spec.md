# platform/display Specification Delta

## ADDED Requirements

### Requirement: The window title names the running game

When a game title is available, the window title SHALL be `psx2 | <title>`;
when no title is available it SHALL be `psx2`. The title SHALL be fixed when
the game is loaded and SHALL NOT change when the emulated video mode changes.

#### Scenario: Disc volume title
- **WHEN** a disc whose volume identifier is `Spyro the Dragon` is mounted
- **THEN** the window title is `psx2 | Spyro the Dragon`

#### Scenario: Cue sheet title
- **WHEN** a cue sheet declares `TITLE "Crash Bandicoot"` before its first track
- **THEN** the window title is `psx2 | Crash Bandicoot`

#### Scenario: Image file stem instead of a serial
- **WHEN** a disc image named `Crash Bandicoot (USA).cue` has no CUE title and its volume identifier is the serial `SCUS-94900`
- **THEN** the window title is `psx2 | Crash Bandicoot (USA)`

#### Scenario: Sideloaded executable
- **WHEN** a host PS-EXE named `CPUADDU.exe` is sideloaded without a disc title
- **THEN** the window title is `psx2 | CPUADDU`

#### Scenario: No title available
- **WHEN** the run has neither a disc title nor a host executable name
- **THEN** the window title is `psx2`

#### Scenario: Video mode change keeps the title
- **WHEN** the game changes the emulated display mode after loading
- **THEN** the window title remains the title chosen at load
