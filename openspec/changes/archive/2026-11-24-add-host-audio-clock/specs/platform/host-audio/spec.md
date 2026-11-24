# Spec Delta

## MODIFIED Requirements

### Requirement: The device starts with enough buffered audio

The host layer SHALL buffer at least three fields of silence before starting
playback, so that startup, presentation, and pacing jitter cannot underrun the
device on the first fields.

#### Scenario: Startup does not underrun
- **WHEN** an audio device is opened and emulation has not yet produced its first field
- **THEN** the device plays at least three fields of buffered silence and reports no underrun

## ADDED Requirements

### Requirement: Queued audio is restored to a target

The host SHALL report the number of frames queued ahead of the device. A field
that begins below the three-field target SHALL cause the machine to produce the
deficit. A queue above the configured maximum SHALL be trimmed to the target.

#### Scenario: A deficient queue is topped up
- **WHEN** a field begins with 1470 frames queued and the target is 2205
- **THEN** the machine produces the 735-frame deficit before the field runs

#### Scenario: A field slower than real time is covered
- **WHEN** a field takes 40 ms and three fields are buffered
- **THEN** playback continues through the field without an underrun and the next field restores the target

#### Scenario: A drained queue recovers
- **WHEN** a stall empties the queue
- **THEN** the following fields produce the deficit until the queue returns to the target

#### Scenario: Surplus is trimmed
- **WHEN** the queue grows beyond the maximum while frames are being delivered
- **THEN** the oldest frames are discarded until the queue returns to the target

#### Scenario: Steady state holds the target
- **WHEN** fields complete at the device's rate for several seconds
- **THEN** the queue stays within one field of the target and no frames are trimmed

### Requirement: Queue depth is measured in output frames

The host SHALL measure queue depth in 44.1 kHz input frames, so the target keeps
the same duration when the device runs at a different sample rate. The host
SHALL NOT change the sample content of the frames it reports.

#### Scenario: A 48 kHz device keeps the same target duration
- **WHEN** the device runs at 48 kHz and the host targets 2205 input frames
- **THEN** the target still represents three fields of 44.1 kHz audio

### Requirement: Underruns and queue depth are observable

The host SHALL count pushes made while the queue is empty, the lowest queue
depth observed, and queue trims, and SHALL report those counts to the operator.

#### Scenario: An empty-queue push is counted
- **WHEN** frames are delivered and the queue reports zero frames pending
- **THEN** the underrun count for the session increases

#### Scenario: A run reports its audio health
- **WHEN** the windowed run exits or the debug flag is enabled
- **THEN** the minimum depth, empty-queue pushes, and trims are printed

### Requirement: The host clock is used only while a device is playing

The host SHALL provide a queue query only after a playback device is open and
SHALL remove it when the device closes. A run with no device SHALL NOT request
frames from the host clock.

#### Scenario: No device means no host requests
- **WHEN** the emulator runs with audio disabled
- **THEN** the host reports no queue depth and the SPU stays on the cycle clock
