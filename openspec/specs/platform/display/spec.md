# platform/display Specification

## Purpose

Defines how the host presents the emulated picture in a window: whole-number
scaling with letterboxing, a 4:3 base image, and a window sizing policy that
leaves sizing under the user's control once the emulator has started.

## Requirements

### Requirement: The picture is presented at whole-number scale

The host SHALL present the emulated picture at the largest whole multiple of its base image that fits the window, centered, and fill any unused window area with the letterbox colour. When the window cannot fit one whole multiple, the host SHALL fit the picture fractionally at the base aspect instead.

#### Scenario: A resize keeps whole pixels
- **WHEN** the window is resized to a size that is not an exact multiple of the base image
- **THEN** the picture is drawn at the largest whole multiple that fits and the remaining area is letterboxed

#### Scenario: An exact multiple leaves no bars
- **WHEN** the window is an exact multiple of the base image
- **THEN** the picture fills the window with no letterbox area

#### Scenario: A window smaller than the base image fits fractionally
- **WHEN** the window is smaller than the base image in either dimension
- **THEN** the picture is drawn at the largest size that fits the window while keeping the base aspect, centered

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

### Requirement: The window opens at the saved geometry
When window geometry from a previous run exists and no explicit scale was requested for this run, the window SHALL open at the saved size and position, clamped to fit the display it reopened on. Without saved geometry it SHALL open at the requested or default scale of the 320x240 base image, reduced to fit the usable desktop.

#### Scenario: Saved geometry is restored
- **WHEN** the application starts and saved window geometry exists
- **THEN** the window opens at the saved size and position

#### Scenario: No saved geometry opens at the default scale
- **WHEN** the application starts with no saved geometry and no scale requested
- **THEN** the window opens at two times the 320x240 base image, reduced to fit the usable desktop if needed

#### Scenario: An explicit scale overrides saved geometry
- **WHEN** the application starts with saved geometry and an explicit scale of 3 for this run
- **THEN** the window opens at three times the base image size, not at the saved size

#### Scenario: An explicit scale that does not fit is reduced
- **WHEN** an explicit scale would not fit the usable desktop
- **THEN** the window opens at the largest whole multiple that fits instead

#### Scenario: Saved geometry on a missing display is recentered
- **WHEN** the saved position does not intersect any connected display
- **THEN** the window opens on the primary display with its saved size clamped to fit

### Requirement: The window geometry is remembered
The windowed size and position SHALL be remembered across runs. Fullscreen and minimized sizes SHALL NOT replace the remembered windowed geometry.

#### Scenario: A resized window reopens at the new size
- **WHEN** the user resizes or moves the window and later starts the application again
- **THEN** the window opens at the size and position from the previous run

#### Scenario: Fullscreen does not overwrite the windowed geometry
- **WHEN** the user runs fullscreen and then returns to a window
- **THEN** the windowed size is the size it had before fullscreen

### Requirement: The window has a fixed minimum size
The window SHALL NOT shrink below 320x240, in the launcher and while a game runs. The minimum SHALL NOT change when the emulated display mode or base image changes.

#### Scenario: Dragging smaller stops at the floor
- **WHEN** the user drags the window below 320x240
- **THEN** the window stops at 320x240

#### Scenario: The floor is the same before boot and while running
- **WHEN** the user drags the launcher window, and later the running game window, below 320x240
- **THEN** the window stops at 320x240 in both states

#### Scenario: A wider base image does not raise the floor
- **WHEN** the emulated display area changes to 512x240
- **THEN** the window minimum stays at 320x240

### Requirement: Display mode changes do not resize the window

A change to the emulated display mode SHALL NOT resize or reposition the window, and SHALL NOT change its minimum size. The host SHALL update the base image and fit the picture inside the existing window.

#### Scenario: Mode change keeps the window
- **WHEN** the emulated display mode changes from 320x240 to 512x240
- **THEN** the window keeps its size and position and the picture is re-letterboxed

#### Scenario: Mode change keeps the window whole
- **WHEN** the emulated display mode changes while the window is not an exact multiple of the new base image
- **THEN** the picture is still drawn at a whole multiple of the new base image

#### Scenario: Mode change to a base larger than the window keeps the window
- **WHEN** the emulated display mode changes so the new base image is larger than the window
- **THEN** the window keeps its size and position and the picture is fitted fractionally inside it

### Requirement: The window title names the running game

When a game title is available, the window title SHALL be `SlopStation | <title>`;
when no title is available it SHALL be `SlopStation`. The title SHALL be fixed when
the game is loaded and SHALL NOT change when the emulated video mode changes.

#### Scenario: Disc volume title
- **WHEN** a disc whose volume identifier is `Spyro the Dragon` is mounted
- **THEN** the window title is `SlopStation | Spyro the Dragon`

#### Scenario: Cue sheet title
- **WHEN** a cue sheet declares `TITLE "Crash Bandicoot"` before its first track
- **THEN** the window title is `SlopStation | Crash Bandicoot`

#### Scenario: Image file stem instead of a serial
- **WHEN** a disc image named `Crash Bandicoot (USA).cue` has no CUE title and its volume identifier is the serial `SCUS-94900`
- **THEN** the window title is `SlopStation | Crash Bandicoot (USA)`

#### Scenario: Sideloaded executable
- **WHEN** a host PS-EXE named `CPUADDU.exe` is sideloaded without a disc title
- **THEN** the window title is `SlopStation | CPUADDU`

#### Scenario: No title available
- **WHEN** the run has neither a disc title nor a host executable name
- **THEN** the window title is `SlopStation`

#### Scenario: Video mode change keeps the title
- **WHEN** the game changes the emulated display mode after loading
- **THEN** the window title remains the title chosen at load

### Requirement: The window opens before a machine exists

The host SHALL create its window and renderer before an emulated machine exists, at the saved geometry when there is one and otherwise sized from the 320x240 base image. The whole-number scaling, letterboxing, and no-resize rules SHALL then apply as the first machine is booted.

#### Scenario: Launcher window sizing
- **WHEN** the application starts with no media, no saved geometry, and the default scale of two
- **THEN** the window opens at 640x480

#### Scenario: First boot keeps the window
- **WHEN** a 256x240 game boots in a window that was sized before the machine existed
- **THEN** the window keeps its size and the picture is re-letterboxed inside it

#### Scenario: Boot does not resize
- **WHEN** the first boot changes the base image from 320x240 to 512x384
- **THEN** the window keeps its size and position

### Requirement: Presentation sync can be turned off

The host SHALL present with vsync by default. The host SHALL offer a
presentation setting that disables vsync so a presented frame does not wait
for the display refresh; with sync disabled the picture may tear.

#### Scenario: Default presentation waits for refresh

- **WHEN** no sync setting has been chosen and a frame is presented
- **THEN** presentation waits for the display refresh as before

#### Scenario: Sync off presents without the refresh wait

- **WHEN** presentation sync is disabled in settings and a frame is presented
- **THEN** the frame is presented immediately without waiting for the refresh

#### Scenario: Sync re-enabled

- **WHEN** presentation sync is turned back on
- **THEN** presenting waits for the display refresh again
