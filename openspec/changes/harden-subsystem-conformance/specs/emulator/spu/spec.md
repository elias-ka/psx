# Spec Delta

## MODIFIED Requirements

### Requirement: Status mode bits follow the control register one sample later

`SPUSTAT` SHALL report the applied transfer mode in bits 0 through 5 and SHALL
lag `SPUCNT` by at most one audio sample. Bits 7, 8, and 9 SHALL report a data
transfer request, a DMA read request, and a DMA write request respectively. The
data-transfer busy flag at bit 10 SHALL read clear when no transfer is in
progress and set while the FIFO is draining or a DMA write is finishing.

#### Scenario: Mode change becomes visible
- **WHEN** software changes the transfer mode and polls the status bits
- **THEN** the status bits match the new mode within one audio sample

#### Scenario: Idle bus reports ready
- **WHEN** no transfer is in progress
- **THEN** the busy flag reads zero

#### Scenario: DMA requests follow the transfer
- **WHEN** a DMA write is queued or the FIFO is not empty
- **THEN** the corresponding request and busy bits are asserted until the data drains

### Requirement: Envelopes follow the attack, decay, sustain, and release phases

A key-on SHALL start the envelope at zero and enter attack. The envelope SHALL
progress through attack, decay, and sustain using the shift, step, mode and
direction fields of the two ADSR registers, and a key-off SHALL switch it to
release. Exponential and linear modes SHALL use the documented step and counter
rules. A shift and step combination of all ones SHALL hold the level unchanged
and SHALL NOT saturate.

#### Scenario: Key on starts from zero
- **WHEN** a voice is keyed on
- **THEN** its envelope level begins at zero and rises

#### Scenario: Decay stops at the sustain level
- **WHEN** a voice reaches its sustain level during decay
- **THEN** its envelope level stops changing while in sustain

#### Scenario: Key off decays to silence
- **WHEN** a voice is keyed off
- **THEN** its envelope level reaches zero and stays there

#### Scenario: Exponential attack is slower near full volume
- **WHEN** an exponential attack rises above the documented threshold
- **THEN** the envelope steps at a reduced rate compared with its linear rate

#### Scenario: All-ones rate holds the level
- **WHEN** an envelope phase uses shift and step bits that encode the all-ones rate
- **THEN** the envelope level neither changes nor saturates while that phase lasts

### Requirement: Pitch modulation uses the previous voice output

A voice with its pitch-modulation bit set SHALL scale its pitch step by the
previous voice's current output, using the documented sign and shift rule. A
previous voice that is not playing SHALL contribute zero output.

#### Scenario: Modulated pitch varies with the modulator
- **WHEN** voice N has pitch modulation enabled and voice N-1 output changes between frames
- **THEN** voice N's sample consumption rate changes between those frames

#### Scenario: Released modulator returns to unity
- **WHEN** the modulating voice stops playing
- **THEN** the modulated voice's pitch step returns to its unmodulated value

### Requirement: CD audio is mixed into the SPU output

While the I2SA input enable bit is set, the SPU SHALL add one CD frame per
output frame, scaled by `AVOLL` and `AVOLR`, to the voice mix. The CD path SHALL
be added after the voice main volume and SHALL NOT be silenced by the SPU
enable or mute bits. The CD source SHALL advance one frame per output frame
whether or not the input enable bit is set; the enable bit SHALL gate only
whether that frame is mixed. When the I2SA enable bit is clear, no CD audio
SHALL be added.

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

#### Scenario: Source keeps time while input is disabled
- **WHEN** CD audio plays while the I2SA enable bit is clear, and software later enables it
- **THEN** the first mixed frame continues from the current CD position rather than replaying stale frames

## ADDED Requirements

### Requirement: The SPU requests interrupt source 9

When a voice fetches the block at IRQA or a data transfer completes while ATTR
bit 6 enables the request, the SPU SHALL request interrupt source 9 and set
STATX bit 6. Writing ATTR bit 6 clear SHALL acknowledge and clear the request.

#### Scenario: Voice reaches IRQA

- **WHEN** a playing voice fetches the block at the IRQA address and ATTR bit 6 is set
- **THEN** STATX bit 6 is set and interrupt source 9 is requested

#### Scenario: Request disabled

- **WHEN** a voice reaches IRQA while ATTR bit 6 is clear
- **THEN** no interrupt source 9 request is made

#### Scenario: Acknowledge clears the flag

- **WHEN** software writes ATTR bit 6 clear after a request
- **THEN** STATX bit 6 clears and the request is released

### Requirement: Volume sweeps follow the documented phase and saturation rules

A voice volume whose bit 15 is set SHALL sweep with the documented shift, step,
direction, mode, and phase fields. With phase inverted and direction increase,
the volume SHALL pass through zero and saturate at `-8000h`. An all-ones rate
SHALL leave the volume unchanged and SHALL NOT saturate. The applied volume
SHALL be readable through `VOLXL` and `VOLXR`.

#### Scenario: Negative phase increase

- **WHEN** a sweep is configured for negative phase and increase from a positive volume
- **THEN** the volume falls through zero and stops at `-8000h`

#### Scenario: All-ones sweep rate

- **WHEN** a sweep uses the all-ones rate
- **THEN** the volume stays at its current level

#### Scenario: Applied volume reads back

- **WHEN** a sweep has advanced the volume and software reads `VOLXL`
- **THEN** the value is the currently applied volume
