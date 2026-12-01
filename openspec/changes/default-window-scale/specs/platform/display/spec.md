# Spec Delta

## MODIFIED Requirements

### Requirement: The window opens at the largest whole multiple that fits

Unless the settings file or the command line request another scale, the window
SHALL open at two times the base image. A requested scale SHALL be reduced only
when it would not fit the usable desktop.

#### Scenario: Large desktop

- **WHEN** the desktop can fit four multiples of the base image and no scale is requested
- **THEN** the window opens at two times the base image

#### Scenario: Small desktop

- **WHEN** the desktop can only fit one multiple and no scale is requested
- **THEN** the window opens at one times the base image

#### Scenario: Explicit scale is honoured

- **WHEN** an explicit scale of 3 is requested
- **THEN** the window opens at three times the base image size

#### Scenario: A scale that does not fit is reduced

- **WHEN** an explicit scale would not fit the usable desktop
- **THEN** the window opens at the largest whole multiple that fits instead

### Requirement: The window opens before a machine exists

The host SHALL create its window and renderer before an emulated machine
exists, using a 320x240 base image for that initial sizing, and SHALL then
apply the existing whole-number scaling, letterboxing, and no-resize rules as
the first machine is booted.

#### Scenario: Launcher window sizing

- **WHEN** the application starts with no media at the default scale of two
- **THEN** the window opens at 640x480

#### Scenario: First boot keeps the window

- **WHEN** a 256x240 game boots in a window that was sized before the machine existed
- **THEN** the window keeps its size and the picture is re-letterboxed inside it

#### Scenario: Boot does not resize

- **WHEN** the first boot changes the base image from 320x240 to 512x384
- **THEN** the window keeps its size and position
