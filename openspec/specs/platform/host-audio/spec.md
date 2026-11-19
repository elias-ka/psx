# platform/host-audio Specification

## Purpose

Defines how the host layer turns the emulator's 44.1 kHz stereo output into a
device stream: bounded latency, in-order delivery, and interruption-free
recovery when the emulator and the audio device drift apart.

## Requirements

### Requirement: Audio delivery keeps a bounded queue

The host layer SHALL keep at most a fixed amount of audio queued ahead of the
device, and SHALL never exceed it by discarding the entire queue. When the bound
is exceeded the host SHALL drop audio in slices small enough to preserve the
stream's continuity.

#### Scenario: An over-full queue is trimmed, not reset
- **WHEN** the queued frame count exceeds the configured bound while frames are being delivered
- **THEN** the oldest frames are discarded up to the bound and the remaining audio stays contiguous

#### Scenario: Latency stays bounded
- **WHEN** the emulator produces frames faster than the device consumes them for several seconds
- **THEN** the queued amount returns to the bound instead of growing without limit

### Requirement: The device starts with enough buffered audio

The host layer SHALL buffer silence before starting playback so that the first
emulated field cannot underrun the device.

#### Scenario: Startup does not underrun
- **WHEN** an audio device is opened and emulation has not yet produced its first field
- **THEN** the device plays buffered silence and reports no underrun for at least the length of one field

### Requirement: Audio reaches the device in chronological order

Frames produced by the SPU SHALL reach the device in the order they were
produced, and frames SHALL NOT be reordered, duplicated, or resampled by the
core.

#### Scenario: Delivery preserves order
- **WHEN** a known sequence of frames is produced and captured at the device boundary
- **THEN** the captured sequence matches the produced sequence
