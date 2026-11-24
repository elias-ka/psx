# Spec Delta

## ADDED Requirements

### Requirement: CD audio is mixed into the SPU output

While the I2SA input enable bit is set, the SPU SHALL add one CD frame per
output frame, scaled by `AVOLL` and `AVOLR`, to the voice mix. The CD path SHALL
be added after the voice main volume and SHALL NOT be silenced by the SPU
enable or mute bits. When the I2SA enable bit is clear, no CD audio SHALL be
added.

#### Scenario: CD audio plays while the SPU is disabled
- **WHEN** the SPU enable and mute bits are clear and the I2SA enable bit is set during CD playback
- **THEN** the output still contains the CD frames

#### Scenario: The input enable gates CD audio
- **WHEN** the I2SA enable bit is clear during CD playback
- **THEN** the output contains no CD audio

#### Scenario: CD volume scales the input
- **WHEN** `AVOLL` and `AVOLR` are set to half volume
- **THEN** the CD contribution is half the supplied frame

#### Scenario: CD audio sums with voices
- **WHEN** voices and CD audio play at the same time
- **THEN** the output contains both, clamped to the signed 16-bit range
