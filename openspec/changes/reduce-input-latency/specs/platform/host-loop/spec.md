# Spec Delta

## MODIFIED Requirements

### Requirement: Controller input crosses as a snapshot

The host SHALL sample controller state at least once per emulated field
independently of how long presentation blocks the main thread, and SHALL
publish it for the worker. The worker SHALL read the newest sampled state
when the emulated controller is polled.

#### Scenario: A key press reaches the next poll
- **WHEN** a key is pressed and the event loop pumps
- **THEN** the next controller poll observes the new state

#### Scenario: A press during presentation reaches the next poll
- **WHEN** a key is pressed while the main thread is blocked presenting a frame
- **THEN** the next controller poll still observes the new state without waiting for presentation to finish

#### Scenario: The last snapshot is used during a move
- **WHEN** the window is inside a native move loop
- **THEN** the worker keeps sampling the last published snapshot

### Requirement: The window keeps presenting without a new frame

The host SHALL present when a new frame is published or the shell interface
needs a redraw, and SHALL keep the last completed frame visible when no new
emulated frame is pending. The host SHALL NOT need to present redundantly on
every main-loop iteration.

#### Scenario: A paused game stays visible

- **WHEN** the game is paused and the window is redrawn
- **THEN** the last completed frame is drawn again with the shell interface above it

#### Scenario: The launcher draws with no frame at all

- **WHEN** no emulated frame has ever been published
- **THEN** the host still presents the window and its shell interface
