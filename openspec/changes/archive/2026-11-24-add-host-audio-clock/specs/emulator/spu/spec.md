# Spec Delta

## MODIFIED Requirements

### Requirement: The sample clock is driven by CPU cycle time

The SPU SHALL produce exactly one stereo frame per 768 CPU cycles when the cycle
clock is selected. Sample generation SHALL consume cycles reported by the
machine step rather than a fixed count per step, so audio timing follows
instruction timing. The cycle clock SHALL be the default whenever no host clock
is selected.

#### Scenario: 768 cycles produce one frame
- **WHEN** the machine runs in cycle-clock mode and executes enough cycles to total 768
- **THEN** the audio sink has received exactly one stereo frame

#### Scenario: Cycle remainder carries over
- **WHEN** 1000 cycles elapse in cycle-clock mode from an empty accumulator
- **THEN** one frame is produced and 232 cycles remain toward the next frame

## ADDED Requirements

### Requirement: The host clock produces frames on request

When the host clock is selected, the SPU SHALL produce exactly the number of
stereo frames the host requests and SHALL NOT advance from elapsed CPU cycles.
Requests SHALL be frame-aligned.

#### Scenario: A host request produces exactly that many frames
- **WHEN** the machine runs in host-clock mode and the host requests 735 frames
- **THEN** the audio sink receives exactly 735 stereo frames

#### Scenario: Host-clock generation ignores CPU cycles
- **WHEN** the machine runs in host-clock mode for a field and no host request is made
- **THEN** the audio sink receives no frames even though CPU cycles elapsed

### Requirement: The clock mode is selected before the first field

A machine SHALL select either the cycle clock or the host clock before it
produces its first frame. A run with a host playback device SHALL select the
host clock; a run with no device SHALL select the cycle clock. Selecting a mode
SHALL NOT reset sample RAM, voice state, or registers.

#### Scenario: Windowed run uses the host clock
- **WHEN** a machine is created with an audio sink whose queue query is filled in by the frontend
- **THEN** the first field produces frames from host requests rather than from elapsed cycles

#### Scenario: Headless run keeps the cycle clock
- **WHEN** a machine runs with no host queue query, as in a WAV capture or a CPU runner
- **THEN** every frame is produced by the cycle clock and the capture is unchanged
