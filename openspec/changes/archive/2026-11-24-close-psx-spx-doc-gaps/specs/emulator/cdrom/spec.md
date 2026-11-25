# emulator/cdrom Spec Delta

## MODIFIED Requirements

### Requirement: Init, Pause, and Stop control the drive state

`Init` SHALL abort reading, set the mode to `20h`, start the motor, and complete.
`Pause` SHALL stop reading while keeping the motor on, but SHALL fail while a
seek is pending. `Stop` SHALL stop reading and clear the motor bit. Each SHALL
report the status before and after the transition.

#### Scenario: Init selects whole-sector size

- **WHEN** `Init` completes
- **THEN** `Getparam` reports mode `20h`

#### Scenario: Pause clears reading

- **WHEN** `Pause` completes during an active read
- **THEN** the status byte no longer reports reading

#### Scenario: Stop clears the motor

- **WHEN** `Stop` completes
- **THEN** the status byte no longer reports the motor on

#### Scenario: Pause during an explicit seek

- **WHEN** `Pause` is sent while a `SeekL` or `SeekP` seek is still in progress
- **THEN** the controller posts the error cause with error byte `80h`, and the
  seek keeps running to its target

#### Scenario: Pause during an implicit read seek

- **WHEN** `Pause` is sent while the implicit seek at the start of `ReadN`,
  `ReadS`, or `Play` is still in progress
- **THEN** the controller posts the error cause with error byte `80h`, and the
  seek keeps running to its target

#### Scenario: Pause after the seek completes

- **WHEN** `Pause` is sent after the seek has finished
- **THEN** the controller acknowledges and completes, the status byte no longer
  reports reading, and the motor bit stays set

## ADDED Requirements

### Requirement: MotorOn reflects the motor state

Command `07h` SHALL start the drive motor and acknowledge and complete with the
resulting status. When the motor is already on it SHALL fail with error byte
`20h`. It SHALL NOT stop reading or playback. With no disc mounted the drive
stays inert, per *An empty drive keeps the device inert*.

#### Scenario: Motor already on

- **WHEN** software sends command `07h` while the motor is spinning
- **THEN** the controller posts the error cause with error byte `20h` and the
  drive state is unchanged

#### Scenario: MotorOn starts a stopped drive

- **WHEN** software sends command `07h` after `Stop`
- **THEN** the controller acknowledges and completes, and the status byte reports
  the motor on

#### Scenario: MotorOn does not pause reading

- **WHEN** software sends command `07h` during an active read
- **THEN** the read continues and the status byte still reports reading

### Requirement: A repeated Init is dropped while one is completing

While an `Init` completion response is still queued, a further `Init` SHALL be
discarded without posting an acknowledge or an error, so the pending acknowledge
and completion are unaffected.

#### Scenario: Second Init before the completion is read

- **WHEN** software sends `Init` twice before reading the first completion
- **THEN** the controller posts exactly one acknowledge and one completion, and
  the second command produces no response

#### Scenario: Init after the completion is read

- **WHEN** software sends `Init` again after the first completion has been read
- **THEN** the controller acknowledges and completes as for a fresh `Init`

### Requirement: Read commands require CDDA for audio sectors

`ReadN` and `ReadS` SHALL fail with error byte `40h` when the sector at the read
position belongs to an audio track and `Setmode` has not enabled CDDA. With CDDA
enabled the read SHALL proceed.

#### Scenario: Audio sector without CDDA

- **WHEN** a read is positioned on an audio track and `Setmode` has not enabled
  CDDA
- **THEN** the controller posts the error cause with error byte `40h` and
  delivers no sectors

#### Scenario: Audio sector with CDDA

- **WHEN** a read is positioned on an audio track and `Setmode` has enabled CDDA
- **THEN** the controller delivers the audio sectors through the data port
