# platform/display Specification

## Purpose

Defines how the host presents the emulated picture in a window: whole-number
scaling with letterboxing, a 4:3 base image, and a window sizing policy that
leaves sizing under the user's control once the emulator has started.

## Requirements

### Requirement: The picture is presented at whole-number scale

The host SHALL present the emulated picture at an integer multiple of its base
image and SHALL fill any unused window area with the letterbox colour. The
picture SHALL NOT be resampled by a fractional factor, whatever size the window
is.

#### Scenario: A resize keeps whole pixels
- **WHEN** the window is resized to a size that is not an exact multiple of the base image
- **THEN** the picture is drawn at the largest whole multiple that fits and the remaining area is letterboxed

#### Scenario: An exact multiple leaves no bars
- **WHEN** the window is an exact multiple of the base image
- **THEN** the picture fills the window with no letterbox area

### Requirement: The base image keeps a 4:3 aspect

The base image the host scales SHALL be the emulated display area corrected to a
4:3 aspect, so a display that is narrower or wider than 4:3 is presented the way
a television showed it.

#### Scenario: Narrow display is widened
- **WHEN** the emulated display area is 256x240
- **THEN** the base image is 320x240

#### Scenario: Four-three display is unchanged
- **WHEN** the emulated display area is 320x240
- **THEN** the base image is 320x240

#### Scenario: Tall display is widened
- **WHEN** the emulated display area is 512x240
- **THEN** the base image is 512x384

### Requirement: The window opens at the largest whole multiple that fits

Unless an explicit scale is requested, the window SHALL open at the largest
whole multiple of the base image that fits the usable desktop, and SHALL never
open larger than the desktop.

#### Scenario: Large desktop
- **WHEN** the desktop can fit four multiples of the base image
- **THEN** the window opens at four times the base image size

#### Scenario: Small desktop
- **WHEN** the desktop can only fit one multiple
- **THEN** the window opens at one times the base image size

#### Scenario: Explicit scale is honoured
- **WHEN** an explicit scale is requested
- **THEN** the window opens at that multiple, reduced only if it would not fit the desktop

### Requirement: Display mode changes do not resize the window

A change to the emulated display mode SHALL NOT resize or reposition the window.
The host SHALL update the base image and letterbox the difference inside the
existing window.

#### Scenario: Mode change keeps the window
- **WHEN** the emulated display mode changes from 320x240 to 512x240
- **THEN** the window keeps its size and position and the picture is re-letterboxed

#### Scenario: Mode change keeps the window whole
- **WHEN** the emulated display mode changes while the window is not an exact multiple of the new base image
- **THEN** the picture is still drawn at a whole multiple of the new base image

### Requirement: The window cannot shrink below the base image

The host SHALL refuse to make the window smaller than the base image, so a
whole-number factor of at least one is always available.

#### Scenario: Dragging smaller stops at the base image
- **WHEN** the window is dragged smaller than the base image
- **THEN** the window stops at the base image size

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
