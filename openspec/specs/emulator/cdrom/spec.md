# emulator/cdrom Specification

## Purpose

Emulates the CD-ROM decoder's host interface and the drive's command, response,
and sector-delivery behavior so software can initialize the drive, read its
table of contents, seek, and transfer sectors into RAM.

## Requirements

### Requirement: The host interface is banked at 0x1F801800

The controller SHALL expose four register banks at `0x1F801800` through
`0x1F801803`, selected by the low two bits written to `0x1F801800`. Reading
`0x1F801800` SHALL return the current bank in bits 0 and 1. A 32-bit read of
`0x1F801800` SHALL return the status byte in all four lanes. `HINTSTS` and
`HINTMSK` SHALL read bits 5 through 7 as one.

#### Scenario: Bank switch

- **WHEN** software writes 1 to `0x1F801800` and reads `0x1F801803`
- **THEN** the read returns `HINTSTS` rather than `HINTMSK`

#### Scenario: Word read of the status register

- **WHEN** software performs a 32-bit read of `0x1F801800`
- **THEN** all four bytes equal the status byte

#### Scenario: Reserved interrupt bits

- **WHEN** software reads `HINTSTS` or `HINTMSK`
- **THEN** bits 5 through 7 read one

### Requirement: Status flags report FIFO and transfer state

`HSTS` SHALL report whether the parameter FIFO is empty and ready, whether the
result FIFO holds a byte, whether a data transfer is requested, and whether a
command is busy. `RESULT` reads SHALL return queued response bytes and pad with
zero after the last byte. A 32-bit `RDDATA` read SHALL return four successive
sector bytes, least significant first.

#### Scenario: Parameter FIFO state

- **WHEN** software writes two parameter bytes and then executes a command
- **THEN** the parameter-empty flag is clear before pickup and set after the command consumes the FIFO

#### Scenario: Result ready

- **WHEN** a command has posted its response
- **THEN** the result-ready flag is set until the last response byte is read

#### Scenario: Word read of the data port

- **WHEN** software performs a 32-bit read of `0x1F801802` with four bytes pending
- **THEN** the value contains those four bytes in increasing address order

### Requirement: A command is held while an interrupt cause is visible

Writing a command byte SHALL set `BUSYSTS` and latch the command. The
controller SHALL execute it only when no cause is visible in `HINTSTS`.
Execution SHALL consume the parameter FIFO, fill the result FIFO, clear
`BUSYSTS`, and post an acknowledge or error cause. A command written while a
cause is visible SHALL run after that cause is cleared rather than being lost.

#### Scenario: Nop acknowledges

- **WHEN** software writes command `01h` (Nop)
- **THEN** the controller clears `BUSYSTS` and posts the acknowledge cause with the status byte

#### Scenario: Command waits for the previous cause

- **WHEN** a cause is visible and software writes another command
- **THEN** the second command executes only after software clears the first cause

#### Scenario: Unsupported command

- **WHEN** software writes a command the controller does not implement
- **THEN** the controller posts the error cause with status `01h` and error byte `40h`

### Requirement: Interrupt causes are delivered in order

The controller SHALL report one cause at a time in `HINTSTS` bits 0 through 2
and SHALL queue later causes until the visible one is cleared through
`HCLRCTL`. Clearing the visible cause SHALL promote the next queued cause.
Interrupt source 2 SHALL be asserted exactly while `(HINTSTS & HINTMSK)` is
nonzero.

#### Scenario: Acknowledge then complete

- **WHEN** a command produces an acknowledge and a completion
- **THEN** the acknowledge is visible first and the completion becomes visible only after `HCLRCTL` clears the acknowledge

#### Scenario: Masked cause does not interrupt

- **WHEN** a cause is visible but its `HINTMSK` bit is clear
- **THEN** `HINTSTS` shows the cause and interrupt source 2 is not asserted

#### Scenario: Clearing the cause releases the line

- **WHEN** software clears the last enabled cause through `HCLRCTL`
- **THEN** interrupt source 2 deasserts

### Requirement: Table-of-contents commands report the disc layout

`GetTN` SHALL return the first and last track numbers in BCD. `GetTD` SHALL
return the start of the requested track, or the lead-out for parameter `00h`,
truncated to whole seconds and expressed in BCD. A track outside the table
SHALL return the invalid-parameter error.

#### Scenario: Track range

- **WHEN** software sends `GetTN` with a fourteen-track disc
- **THEN** the response is status, `01h`, and `14h`

#### Scenario: Track start

- **WHEN** software sends `GetTD` for track 2
- **THEN** the response is status, minutes, and seconds of that track's INDEX 01, truncated to the second

#### Scenario: Lead-out

- **WHEN** software sends `GetTD` with parameter `00h`
- **THEN** the response reports the start of the lead-out

#### Scenario: Missing track

- **WHEN** software requests a track number larger than the last track
- **THEN** the controller posts the error cause with error byte `10h`

### Requirement: Location commands report the position and sector header

`GetlocL` SHALL return the current data sector's 4-byte header followed by its
4-byte subheader, or the invalid-data error when the current sector is not a
data sector. `GetlocP` SHALL return track, index, relative MSF, and absolute MSF
for the current position, all in BCD.

#### Scenario: After a seek into a data track

- **WHEN** software seeks into track 1 and sends `GetlocL`
- **THEN** the response contains that sector's minute, second, frame, mode, and subheader bytes

#### Scenario: Audio position

- **WHEN** the current position is inside an audio track and software sends `GetlocP`
- **THEN** the response contains the audio track number and both relative and absolute MSF

#### Scenario: No data sector

- **WHEN** software sends `GetlocL` while no data sector is current
- **THEN** the controller posts the error cause with error byte `80h`

### Requirement: Seek commands complete at the target position

`Setloc` SHALL store a target position without moving the head. `SeekL` and
`SeekP` SHALL acknowledge, report seeking in the status byte while in progress,
and complete after an emulated delay with the position at the target and the
seeking bit clear. A target at or beyond the lead-out SHALL report a seek error.

#### Scenario: Seek completes

- **WHEN** software sends `Setloc` and `SeekL` for a position inside the disc
- **THEN** the acknowledge reports seeking and the completion reports the new status with seeking clear

#### Scenario: Seek past the lead-out

- **WHEN** software seeks to a position beyond the last sector
- **THEN** the controller posts the error cause with the seek-error status

### Requirement: Read commands seek before delivering sectors

`ReadN` and `ReadS` SHALL acknowledge with the seeking bit and complete an
implicit seek to the `Setloc` target without posting a separate completion
cause. The status byte SHALL report seeking during the seek and reading once
delivery begins.

#### Scenario: Implicit seek

- **WHEN** software sends `ReadN` after `Setloc`
- **THEN** the acknowledge reports seeking and the first data-ready follows the seek without a completion cause

#### Scenario: Reading status

- **WHEN** the implicit seek has completed
- **THEN** the status byte reports reading

### Requirement: Read commands deliver sectors at the disc rate

After the implicit seek the controller SHALL decode one sector per sector period
and advance the position. The period SHALL be 451584 cycles at single speed and
half that at double speed. When a data-ready cause is still visible, sectors
decoded in between SHALL be skipped so the newest sector is delivered. Reaching
the lead-out SHALL post the end cause once.

#### Scenario: Single-speed sector period

- **WHEN** a read is active at single speed
- **THEN** consecutive data-ready causes are 451584 cycles apart

#### Scenario: Double-speed sector period

- **WHEN** `Setmode` selects double speed and a read is active
- **THEN** consecutive data-ready causes are 225792 cycles apart

#### Scenario: Skips sectors while a cause is pending

- **WHEN** software leaves a data-ready cause unacknowledged for three sector periods
- **THEN** the next delivered sector is three positions later than the pending one

#### Scenario: End of disc

- **WHEN** reading reaches the lead-out
- **THEN** the controller posts the end cause and stops advancing

### Requirement: The data port exposes a 2048- or 2340-byte window

After a data-ready cause, setting `BFRD` SHALL prepare the current sector and
set the data-request flag while bytes remain. `RDDATA` SHALL return the sector
in 2048-byte or 2340-byte form according to `Setmode` bit 5, padding or
repeating bytes at the end as documented, and SHALL clear the data-request flag
when the window is exhausted.

#### Scenario: 2048-byte window

- **WHEN** `Setmode` bit 5 is clear and a Mode 2 Form 1 sector is read
- **THEN** the data port returns 2048 bytes of user data

#### Scenario: 2340-byte window

- **WHEN** `Setmode` bit 5 is set
- **THEN** the data port returns the sector from its header onward, omitting the 12 sync bytes

#### Scenario: Data request clears

- **WHEN** software reads the last byte of the prepared window
- **THEN** the data-request flag clears

### Requirement: Mode and filter commands control sector delivery

`Setmode` SHALL record speed, sector size, XA mode, filtering, report mode,
auto-pause, and CDDA selection. With XA mode enabled, Mode 2 real-time audio
sectors SHALL NOT produce a data-ready cause. With filtering enabled, real-time
audio sectors whose file or channel differs from `Setfilter` SHALL NOT produce
a data-ready cause. All other sectors SHALL be delivered.

#### Scenario: Real-time XA is consumed

- **WHEN** XA mode is enabled and the next sector is a real-time audio sector
- **THEN** no data-ready cause is posted for it

#### Scenario: Data sectors still arrive

- **WHEN** XA mode is enabled and the next sector is a data sector
- **THEN** a data-ready cause is posted

#### Scenario: Filter mismatch

- **WHEN** filtering is enabled, the sector is real-time audio, and its file or channel differs from the filter
- **THEN** no data-ready cause is posted

### Requirement: Init, Pause, and Stop control the drive state

`Init` SHALL abort reading, set the mode to `20h`, start the motor, and complete.
`Pause` SHALL stop reading while keeping the motor on. `Stop` SHALL stop reading
and clear the motor bit. Each SHALL report the status before and after the
transition.

#### Scenario: Init selects whole-sector size

- **WHEN** `Init` completes
- **THEN** `Getparam` reports mode `20h`

#### Scenario: Pause clears reading

- **WHEN** `Pause` completes during an active read
- **THEN** the status byte no longer reports reading

#### Scenario: Stop clears the motor

- **WHEN** `Stop` completes
- **THEN** the status byte no longer reports the motor on

### Requirement: GetID reports a licensed disc for the image region

`GetID` SHALL acknowledge and then complete with a status byte, flags, disc type
`20h`, an ATIP byte, and the four-byte SCEx string matching the disc's region.

#### Scenario: American image

- **WHEN** `GetID` runs against a disc whose license area reports America
- **THEN** the completion response ends with `53h 43h 45h 41h` (`SCEA`)

#### Scenario: European image

- **WHEN** `GetID` runs against a disc whose license area reports Europe
- **THEN** the completion response ends with `53h 43h 45h 45h` (`SCEE`)

### Requirement: Test commands report controller identity

Test subfunction `20h` SHALL return the controller date and version bytes,
`21h` SHALL return the door and head switches, and `22h` SHALL return the
region string. An unknown subfunction SHALL return the invalid-subfunction
error.

#### Scenario: Version

- **WHEN** software sends `Test 20h`
- **THEN** the acknowledge contains four bytes: year, month, day, and version

#### Scenario: Region string

- **WHEN** software sends `Test 22h` and the disc region is America
- **THEN** the acknowledge contains `for U/C`

#### Scenario: Unknown subfunction

- **WHEN** software sends a Test subfunction the controller does not implement
- **THEN** the controller posts the error cause with error byte `10h`

### Requirement: A decoder reset clears controller state

Setting `HCLRCTL` bit 7 or resetting the machine SHALL return the controller to
bank 0 with empty FIFOs, no visible cause, and no active read. The disc image
SHALL remain mounted.

#### Scenario: Reset clears a pending cause

- **WHEN** a cause is visible and software sets `HCLRCTL` bit 7
- **THEN** `HINTSTS` reads zero and `HINTMSK` is cleared

#### Scenario: Reset keeps the disc

- **WHEN** the machine is reset with an image mounted
- **THEN** a following `GetTN` still reports the disc's track range

### Requirement: An empty drive keeps the device inert

With no disc image attached, the controller SHALL NOT raise interrupts and its
registers SHALL read as zero, so BIOS, CPU, and GPU runs behave as they did
before the device existed.

#### Scenario: No image reads zero

- **WHEN** software reads `0x1F801800` with no image attached
- **THEN** all eight bits are zero and interrupt source 2 is not asserted

#### Scenario: BIOS boot is unchanged

- **WHEN** the emulator boots the BIOS with no `--cd` argument
- **THEN** the boot reaches the sideload hook within the existing budget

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
