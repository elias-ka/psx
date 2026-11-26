# Spec Delta

## MODIFIED Requirements

### Requirement: Play starts an audio track

`Play` SHALL start CD-DA playback at the pending `Setloc` target, or at the
current position when no `Setloc` is pending. A track parameter SHALL start that
track, and a parameter above the last track SHALL restart the current track. The
command SHALL acknowledge with the seeking bit, complete an emulated seek, and
then report playing. A data track SHALL be rejected with an error and SHALL NOT
start playback.

#### Scenario: Play an audio track
- **WHEN** software sends `Play` with the number of an audio track
- **THEN** the drive acknowledges, reports the playing status bit, and supplies that track's frames

#### Scenario: Play uses the pending Setloc
- **WHEN** software sends `Setloc` for a position inside an audio track and then sends `Play` with no parameter
- **THEN** playback starts at the `Setloc` position rather than the track's start

#### Scenario: Play resumes at the current position
- **WHEN** software sends `Play` with no parameter and no `Setloc` is pending
- **THEN** playback starts at the current position

#### Scenario: Play reports seeking
- **WHEN** `Play` needs to move the head
- **THEN** the acknowledge reports seeking and the playing bit appears only after the seek completes

#### Scenario: Play rejects a data track
- **WHEN** `Play` names a data track
- **THEN** the drive reports an error and does not enter the playing state

#### Scenario: Play stops data reading
- **WHEN** `Play` is issued while the drive is reading data sectors
- **THEN** data delivery stops and CD-DA playback starts

### Requirement: Read commands require CDDA for audio sectors

`ReadN` and `ReadS` SHALL fail with error byte `40h` when the sector at the read
position belongs to an audio track and `Setmode` bit 0 (CDDA) is clear. With
CDDA enabled the read SHALL proceed. `Setmode` bit 7 (double speed) SHALL NOT
enable audio reads.

#### Scenario: Audio sector without CDDA

- **WHEN** a read is positioned on an audio track and `Setmode` bit 0 is clear
- **THEN** the controller posts the error cause with error byte `40h` and
  delivers no sectors

#### Scenario: Audio sector with CDDA

- **WHEN** a read is positioned on an audio track and `Setmode` bit 0 is set
- **THEN** the controller delivers the audio sectors through the data port

#### Scenario: Double speed does not enable audio

- **WHEN** `Setmode` sets only bit 7 and a read is positioned on an audio track
- **THEN** the controller posts the error cause with error byte `40h`

### Requirement: Location commands report the position and sector header

`GetlocL` SHALL return the current data sector's 4-byte header followed by its
4-byte subheader, or the invalid-data error when the current sector is not a
data sector. `GetlocP` SHALL return track, index, relative MSF, and absolute MSF
for the newest decoded sector, all in BCD. After a read command's acknowledge,
`GetlocL` SHALL report the target sector. Both commands SHALL fail with error
byte `80h` while the drive is spun down or seeking.

#### Scenario: After a seek into a data track

- **WHEN** software seeks into track 1 and sends `GetlocL`
- **THEN** the response contains that sector's minute, second, frame, mode, and subheader bytes

#### Scenario: Audio position

- **WHEN** the current position is inside an audio track and software sends `GetlocP`
- **THEN** the response contains the audio track number and both relative and absolute MSF

#### Scenario: No data sector

- **WHEN** software sends `GetlocL` while no data sector is current
- **THEN** the controller posts the error cause with error byte `80h`

#### Scenario: GetlocL after the read acknowledge

- **WHEN** software sends `GetlocL` after `ReadN` acknowledges but before the first sector cause
- **THEN** the response describes the target sector instead of returning an error

#### Scenario: Location while spun down

- **WHEN** the drive motor is off and software sends `GetlocP`
- **THEN** the controller posts the error cause with error byte `80h`

### Requirement: Read commands seek before delivering sectors

`ReadN` and `ReadS` SHALL acknowledge with the seeking bit and complete an
implicit seek to a pending `Setloc` target without posting a separate completion
cause. Without a pending `Setloc`, the command SHALL continue from the current
position, or from the pause point after a `Pause`. The status byte SHALL report
seeking during the seek and reading once delivery begins.

#### Scenario: Implicit seek

- **WHEN** software sends `ReadN` after `Setloc`
- **THEN** the acknowledge reports seeking and the first data-ready follows the seek without a completion cause

#### Scenario: Reading status

- **WHEN** the implicit seek has completed
- **THEN** the status byte reports reading

#### Scenario: Read continues without Setloc

- **WHEN** software sends `ReadN` again without a new `Setloc`
- **THEN** delivery continues from the current position instead of re-seeking to the previous target

#### Scenario: Read resumes after Pause

- **WHEN** software sends `ReadN` after `Pause` and no new `Setloc`
- **THEN** delivery resumes from the pause point

## ADDED Requirements

### Requirement: Real-time XA-ADPCM is decoded into the CD audio path

With `Setmode` bit 6 (XA-ADPCM) enabled, a Mode 2 real-time audio sector SHALL
be decoded and supplied to the SPU CD input instead of the data port. When
`Setmode` bit 3 (filter) is enabled, a sector whose file or channel differs from
`Setfilter` SHALL be skipped. `HSTS` bit 2 SHALL report while XA playback is
active.

#### Scenario: Matching XA sector is decoded

- **WHEN** XA mode is enabled and a real-time audio sector matches the filter
- **THEN** its audio is supplied to the SPU CD input and no data-ready cause is posted

#### Scenario: Filter mismatch is skipped

- **WHEN** filtering is enabled and a real-time audio sector's file or channel differs from `Setfilter`
- **THEN** the sector produces no audio and no data-ready cause

#### Scenario: XA disabled delivers data

- **WHEN** `Setmode` bit 6 is clear and the sector is a real-time audio sector
- **THEN** the sector is delivered through the data port as before

#### Scenario: Playback status

- **WHEN** XA audio is playing
- **THEN** `HSTS` bit 2 reads one and returns to zero when playback ends

### Requirement: GetQ reports subchannel Q

Command `1Dh` SHALL acknowledge and complete with the ten-byte subchannel Q
payload and the peak level byte. An unsupported request SHALL return the
invalid-parameter error.

#### Scenario: GetQ returns Q data

- **WHEN** software sends command `1Dh`
- **THEN** the completion contains ADR/control, track, index, relative and absolute MSF, and CRC bytes

#### Scenario: Peak byte follows Q

- **WHEN** the ten Q bytes have been read from the completion
- **THEN** one more byte reports the peak level

#### Scenario: Unsupported request

- **WHEN** software sends a `1Dh` parameter the controller does not support
- **THEN** the controller posts the error cause with error byte `10h`
