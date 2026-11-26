# emulator/spu Specification

## Purpose

Models the PlayStation Sound Processing Unit: its register window, 512 KiB
sample RAM, 24 ADPCM voices with envelopes, noise and pitch modulation, and the
mixed stereo output the emulator hands to the host audio device.

## Requirements

### Requirement: SPU registers are memory-mapped halfwords

The SPU SHALL expose a 16-bit register file across `0x1F801C00..0x1F801FFF` in
all three CPU segments. Halfword writes SHALL be readable back through the same
address, except voice status and volume registers whose reads are computed by
the device. A word read SHALL combine two successive halfwords.

#### Scenario: Halfword round trip
- **WHEN** software writes `0x1234` to `0x1F801D80` and reads it back as a halfword
- **THEN** the read returns `0x1234`

#### Scenario: Word access spans both halfwords
- **WHEN** software writes a word to `0x1F801D80` and reads the same word back
- **THEN** the low halfword is the value written to `0x1F801D80` and the high halfword is the value written to `0x1F801D82`

#### Scenario: Registers are reachable through the uncached segment
- **WHEN** software accesses the register window through `0x9F801D80`
- **THEN** it observes the same state as through `0x1F801D80`

### Requirement: Eight-bit writes follow the SPU bus rules

An 8-bit write to an odd SPU address SHALL have no effect. An 8-bit write to an
even SPU address SHALL be applied as a halfword write. An 8-bit read SHALL
return the addressed byte of the halfword register.

#### Scenario: Odd byte write is ignored
- **WHEN** software writes one byte to `0x1F801D81`
- **THEN** `0x1F801D80` is unchanged

#### Scenario: Even byte write reaches the register
- **WHEN** software writes one byte to `0x1F801D80`
- **THEN** `0x1F801D80` reflects that byte

#### Scenario: Byte read returns the addressed half
- **WHEN** `0x1F801D80` holds `0x1234` and software reads the byte at `0x1F801D81`
- **THEN** the read returns `0x12`

### Requirement: Sample RAM starts clear and is writable through the transfer interface

The SPU SHALL own 512 KiB of sample RAM that is not CPU-addressable directly.
Software SHALL reach it by writing a transfer address in 8-byte units, filling
the data FIFO, and selecting a transfer mode. RAM SHALL read back as zero after
reset.

#### Scenario: RAM is clear after reset
- **WHEN** a machine is created and a DMA read returns sample RAM
- **THEN** every transferred word is zero

#### Scenario: Manual write places data at the transfer address
- **WHEN** software sets the transfer address to a value and writes FIFO halfwords in manual-write mode
- **THEN** those halfwords appear at that address in sample RAM, in order

#### Scenario: The transfer address does not advance
- **WHEN** a manual-write block completes
- **THEN** reading the transfer-address register returns the value software wrote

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

### Requirement: Voice playback decodes SPU-ADPCM sample RAM

A keyed-on voice SHALL decode its sample as a sequence of 16-byte blocks of 28
samples, apply the shift and adaptive filter named by the block header, and
advance through blocks at the rate set by its pitch register. Loop-start and
loop-end header flags SHALL update the repeat address and loop the voice.

#### Scenario: Pitch of one produces one sample per frame
- **WHEN** a voice plays with its pitch register set to `0x1000`
- **THEN** the voice consumes one stored sample per output frame

#### Scenario: Loop end jumps to the repeat address
- **WHEN** a voice reaches a block whose loop-end flag is set and loop-repeat is also set
- **THEN** playback continues from the voice's repeat address

#### Scenario: Loop end without repeat releases the voice
- **WHEN** a voice reaches a block whose loop-end flag is set without loop-repeat
- **THEN** the voice enters release and its envelope decays to zero

### Requirement: The pitch counter interpolates between stored samples

A voice SHALL maintain a pitch counter whose integer part selects the stored
sample and whose high fraction bits select an interpolation index. The output
SHALL be the four-point interpolation of the current and three previous samples
using the documented gaussian table.

#### Scenario: Fractional pitch interpolates
- **WHEN** a voice plays with its pitch register set to `0x0800`
- **THEN** two output frames are produced for each stored sample and consecutive frames differ in value

#### Scenario: Integer position reproduces the sample
- **WHEN** the pitch counter's fraction bits are zero
- **THEN** the output equals the decoded sample at that position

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

### Requirement: Key-on and key-off update voice status

`KON` SHALL start the envelope and playback for the addressed voices. `KOF`
SHALL move them to release. A voice SHALL clear its `ENDX` status bit when keyed
on and set it when it reaches a loop end.

#### Scenario: Key on clears the end flag
- **WHEN** software keys on a voice whose end flag is set
- **THEN** that voice's end flag reads clear

#### Scenario: Loop end sets the end flag
- **WHEN** a keyed-on voice reaches a loop-end block
- **THEN** that voice's end flag reads set

### Requirement: Noise voices replace sample playback with the noise generator

A voice with its noise-mode bit set SHALL output the shared noise generator's
current 16-bit level instead of decoded samples, scaled by its envelope. The
noise clock SHALL follow the noise shift and step fields of the control
register.

#### Scenario: Noise voice is not silent
- **WHEN** a voice with a non-zero envelope, non-zero volume, and noise mode enabled is keyed on with no sample data present
- **THEN** its output is non-zero and varies between frames

#### Scenario: Non-noise voice ignores the generator
- **WHEN** the same voice has noise mode disabled and its sample data is zero
- **THEN** its output is zero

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

### Requirement: Voices mix with per-voice and main volume

Each voice's output SHALL be scaled by its current envelope and its left and
right voice volumes, summed with the other voices, scaled by the main volume,
and saturated to signed 16-bit. Voice output SHALL be silent while the control
register's enable or unmute bit is clear; the CD input path is governed
separately by the I2SA enable bit.

#### Scenario: Voice is panned left
- **WHEN** a voice plays with full left volume and zero right volume
- **THEN** the left frame is non-zero and the right frame is zero

#### Scenario: Disabled SPU silences voices
- **WHEN** the control register has the enable bit clear
- **THEN** every produced voice frame is zero, while CD audio still follows the I2SA enable bit

#### Scenario: Muted SPU silences voices
- **WHEN** the control register has the unmute bit clear
- **THEN** every produced voice frame is zero, while CD audio still follows the I2SA enable bit

#### Scenario: Mixing saturates rather than wrapping
- **WHEN** many voices play at full volume
- **THEN** each frame is clamped to the signed 16-bit range

### Requirement: Audio reaches the host through an optional sink

The machine SHALL deliver produced frames to a host sink supplied at creation.
When no sink is supplied, frames SHALL be discarded without affecting emulated
state, so headless runs remain deterministic.

#### Scenario: No sink is harmless
- **WHEN** a machine runs with no audio sink for a full field
- **THEN** emulation proceeds and no frames are delivered

#### Scenario: Frames are delivered in order
- **WHEN** a sink is supplied and a field runs
- **THEN** the frames it receives are the frames the voices produced, in chronological order

### Requirement: SPU state resets to power-on values

Creating or resetting a machine SHALL clear sample RAM, all voice state, the
control and status registers, the transfer address, the FIFO, and the noise
generator, and SHALL leave the SPU silent.

#### Scenario: Reset clears control registers
- **WHEN** software writes the control register and then the machine is reset
- **THEN** the control and status registers read zero

#### Scenario: Reset clears playback
- **WHEN** a voice is playing and the machine is reset
- **THEN** no frame after the reset is produced from that voice's previous state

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
