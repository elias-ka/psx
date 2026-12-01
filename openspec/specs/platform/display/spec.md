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

Unless the settings file or the command line request another scale, the window
SHALL open at one times the base image. A requested scale SHALL be reduced only
when it would not fit the usable desktop.

#### Scenario: Large desktop

- **WHEN** the desktop can fit four multiples of the base image and no scale is requested
- **THEN** the window still opens at one times the base image

#### Scenario: Small desktop

- **WHEN** the desktop can only fit one multiple and no scale is requested
- **THEN** the window opens at one times the base image

#### Scenario: Explicit scale is honoured

- **WHEN** an explicit scale of 2 is requested
- **THEN** the window opens at two times the base image size

#### Scenario: A scale that does not fit is reduced

- **WHEN** an explicit scale would not fit the usable desktop
- **THEN** the window opens at the largest whole multiple that fits instead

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

When a game title is available, the window title SHALL be `psx | <title>`;
when no title is available it SHALL be `psx`. The title SHALL be fixed when
the game is loaded and SHALL NOT change when the emulated video mode changes.

#### Scenario: Disc volume title
- **WHEN** a disc whose volume identifier is `Spyro the Dragon` is mounted
- **THEN** the window title is `psx | Spyro the Dragon`

#### Scenario: Cue sheet title
- **WHEN** a cue sheet declares `TITLE "Crash Bandicoot"` before its first track
- **THEN** the window title is `psx | Crash Bandicoot`

#### Scenario: Image file stem instead of a serial
- **WHEN** a disc image named `Crash Bandicoot (USA).cue` has no CUE title and its volume identifier is the serial `SCUS-94900`
- **THEN** the window title is `psx | Crash Bandicoot (USA)`

#### Scenario: Sideloaded executable
- **WHEN** a host PS-EXE named `CPUADDU.exe` is sideloaded without a disc title
- **THEN** the window title is `psx | CPUADDU`

#### Scenario: No title available
- **WHEN** the run has neither a disc title nor a host executable name
- **THEN** the window title is `psx`

#### Scenario: Video mode change keeps the title
- **WHEN** the game changes the emulated display mode after loading
- **THEN** the window title remains the title chosen at load

### Requirement: The window opens before a machine exists

The host SHALL create its window and renderer before an emulated machine
exists, using a 320x240 base image for that initial sizing, and SHALL then
apply the existing whole-number scaling, letterboxing, and no-resize rules as
the first machine is booted.

#### Scenario: Launcher window sizing

- **WHEN** the application starts with no media at the default scale of one
- **THEN** the window opens at 320x240

#### Scenario: First boot keeps the window

- **WHEN** a 256x240 game boots in a window that was sized before the machine existed
- **THEN** the window keeps its size and the picture is re-letterboxed inside it

#### Scenario: Boot does not resize

- **WHEN** the first boot changes the base image from 320x240 to 512x384
- **THEN** the window keeps its size and position

### Requirement: The pre-boot window has the same minimum as a running game

While no machine exists the host SHALL refuse to shrink the window below the
320x240 base image, the same floor the running game uses.

#### Scenario: Dragging smaller before boot

- **WHEN** the user drags the launcher window below 320x240
- **THEN** the window stops at 320x240

#### Scenario: The game minimum still applies

- **WHEN** a machine is running
- **THEN** the window minimum is the base-image size as specified for the running game
