# Spec Delta

## MODIFIED Requirements

### Requirement: The window loop and emulation run on different threads

While a machine is running, the host SHALL own the window, renderer, texture,
and event pump on the main thread, and SHALL run the machine, the host audio
clock, and frame capture on a worker thread. The threads SHALL share only
published frames, an input snapshot, and lifecycle signals.

#### Scenario: Dragging the window keeps the game running
- **WHEN** the user drags the window's title bar
- **THEN** the worker keeps emulating and producing audio while the window moves

#### Scenario: A slow presenter does not slow emulation
- **WHEN** presentation takes longer than one emulated field
- **THEN** the worker keeps its field cadence and the presenter drops the frames it could not show

## ADDED Requirements

### Requirement: The worker exists only while a machine runs

The host SHALL create the emulation worker when a machine starts and SHALL have
no worker thread while the launcher is shown, so the launcher runs entirely on
the main thread.

#### Scenario: Launcher has no worker

- **WHEN** the application starts in the launcher state
- **THEN** no emulation worker thread exists

#### Scenario: Returning to the launcher joins the worker

- **WHEN** the user returns to the launcher from a running game
- **THEN** the worker is joined before the machine is destroyed and the launcher is shown

### Requirement: Pausing joins the worker and resuming restarts it

Pause SHALL stop and join the worker, and resume SHALL start a new worker over
the same machine, which continues from the point where it stopped.

#### Scenario: Pause stops production

- **WHEN** a game is paused
- **THEN** the worker is joined and no further emulated fields or audio are produced

#### Scenario: Resume keeps the machine

- **WHEN** a paused game is resumed
- **THEN** a new worker runs the same machine without rebuilding it or reloading media

### Requirement: The window keeps presenting without a new frame

The host SHALL present every main-loop iteration, drawing the last completed
frame and the shell interface when no new emulated frame is pending.

#### Scenario: A paused game stays visible

- **WHEN** the game is paused and the window is redrawn
- **THEN** the last completed frame is drawn again with the shell interface above it

#### Scenario: The launcher draws with no frame at all

- **WHEN** no emulated frame has ever been published
- **THEN** the host still presents the window and its shell interface
