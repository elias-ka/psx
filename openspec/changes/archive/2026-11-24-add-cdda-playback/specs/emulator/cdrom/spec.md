# Spec Delta

## ADDED Requirements

### Requirement: Play starts an audio track

`Play` SHALL start CD-DA playback from the start of the requested audio track,
enter the playing state, set the status playing bit, clear the reading state,
and acknowledge the command. A track that is not an audio track SHALL be
rejected with an error and SHALL NOT start playback.

#### Scenario: Play an audio track
- **WHEN** software sends `Play` with the number of an audio track
- **THEN** the drive acknowledges, reports the playing status bit, and supplies that track's frames

#### Scenario: Play rejects a data track
- **WHEN** `Play` names a data track
- **THEN** the drive reports an error and does not enter the playing state

#### Scenario: Play stops data reading
- **WHEN** `Play` is issued while the drive is reading data sectors
- **THEN** data delivery stops and CD-DA playback starts

### Requirement: CD-DA playback advances one frame per output frame

While playing, the drive SHALL expose exactly one stereo frame for each SPU
output frame. A 2352-byte audio sector SHALL supply 588 frames in order, and
the cursor SHALL move to the next sector when the current sector is exhausted.
Each frame SHALL be signed 16-bit little-endian left then right.

#### Scenario: One sector is 588 frames
- **WHEN** playback starts at a sector boundary
- **THEN** the first 588 requested frames come from that sector

#### Scenario: Frames keep their order
- **WHEN** known samples are stored at the start of an audio sector
- **THEN** the supplied frames match them in order

#### Scenario: The next sector follows
- **WHEN** the 588th frame of a sector has been supplied
- **THEN** the next frame comes from the following sector

### Requirement: Audio playback stops at the end of the track

At the end of the audio track or at the lead-out, playback SHALL stop, the
playing status bit SHALL clear, and the drive SHALL supply silence. When the
mode auto-pause bit is set, the drive SHALL also report the end cause.

#### Scenario: Track end stops playback
- **WHEN** the last frame of the last sector of the track has been supplied
- **THEN** the playing status clears and further frames are silent

#### Scenario: Auto-pause reports the end
- **WHEN** the mode auto-pause bit is set and the track ends
- **THEN** the drive reports the end cause

### Requirement: The CD volume matrix scales playback

Playback SHALL apply the ATV0 through ATV3 matrix to every frame, where ATV0
scales left-to-left, ATV1 left-to-right, ATV2 right-to-right, and ATV3
right-to-left. Until software writes the matrix, it SHALL be unity, so left
stays left and right stays right at full volume.

#### Scenario: Unity matrix
- **WHEN** the matrix has never been written
- **THEN** each frame's left and right samples pass through unchanged

#### Scenario: Swap channels
- **WHEN** the matrix routes left input to the right output and right input to the left output
- **THEN** the supplied frames have their channels swapped

#### Scenario: Scale one side
- **WHEN** ATV0 is set to half volume and the other terms remain unity
- **THEN** the left output is half the left input and the right output is unchanged

### Requirement: Mute and Demute control CD audio

`Mute` SHALL silence CD-DA output without stopping playback, and `Demute`
SHALL restore it. Both commands SHALL acknowledge.

#### Scenario: Mute silences without stopping
- **WHEN** `Mute` is sent during playback
- **THEN** supplied frames are silent while the playing status remains set

#### Scenario: Demute restores the sound
- **WHEN** `Demute` is sent after `Mute`
- **THEN** the track's frames are supplied again
