# emulator/disc Specification

## Purpose

Loads a disc image and exposes its track layout, addressing, and sector contents
to the emulated CD-ROM drive.

## Requirements

### Requirement: Disc images load read-only without entering the persistent arena

The disc loader SHALL accept a BIN/CUE pair or a plain ISO image, resolve every
file a cue sheet references relative to that cue sheet, and expose the image
bytes read-only. A cue sheet SHALL be accepted when it gives each track its own
BIN file, up to the disc's track limit. Image contents SHALL NOT be copied into
the machine's persistent arena.

#### Scenario: Single-file cue

- **WHEN** a cue sheet names one 2352-byte BIN file with one Mode 2 track
- **THEN** the disc reports one data track and sector reads return bytes from that file

#### Scenario: Multi-file cue

- **WHEN** a cue sheet references a second BIN file for later tracks
- **THEN** sectors in those tracks are read from the second file

#### Scenario: One file per track

- **WHEN** a cue sheet gives each of fourteen tracks its own BIN file, with track 1 as Mode 2 data and tracks 2 through 14 as audio
- **THEN** the disc loads successfully and reports fourteen tracks whose sectors are read from their respective files

#### Scenario: Large image stays out of the arena

- **WHEN** a 700 MB image is loaded while the machine's persistent arena is 64 MB
- **THEN** loading succeeds and the arena's allocation position does not grow by the image size

#### Scenario: Unsupported track mode

- **WHEN** a cue sheet names a track mode the loader does not support
- **THEN** loading fails with a diagnostic instead of producing a partial disc

### Requirement: The track table follows cue index positions

The disc SHALL build an ordered track table from the cue sheet. Each track's
start SHALL come from its INDEX 01 position, its pregap from INDEX 00 when
present, and its type SHALL be data or audio. A track SHALL NOT extend past the
end of the file that holds its sectors: its end SHALL be the next track's INDEX
01 position clamped to that file's last sector. The lead-out SHALL begin where
the final track ends.

#### Scenario: Mixed-mode disc

- **WHEN** a cue sheet declares one data track followed by thirteen audio tracks
- **THEN** the disc reports fourteen tracks in order, with track 1 as data and tracks 2 through 14 as audio

#### Scenario: Lead-out position

- **WHEN** the last track ends at absolute MSF 44:10:52
- **THEN** the disc reports the lead-out at that position and rejects reads at or beyond it as end of disc

#### Scenario: Middle track tail

- **WHEN** every track has its own file whose INDEX 01 is two seconds after its INDEX 00
- **THEN** each track's final sector is read from that track's own file and no track reads past the end of its file

#### Scenario: Declared pregap

- **WHEN** a cue sheet inserts a PREGAP between two tracks
- **THEN** the preceding track ends at its own last sector instead of spanning the gap

### Requirement: MSF and LBA use the 150-sector offset

Absolute MSF addresses SHALL map to logical block addresses with a 150-sector
offset, so LBA 0 is `00:02:00`. Command parameters and responses that carry MSF
SHALL be packed binary-coded decimal.

#### Scenario: LBA to MSF

- **WHEN** the disc converts LBA 0 and LBA 150 to absolute MSF
- **THEN** the results are `00:02:00` and `00:04:00` in BCD

#### Scenario: MSF to LBA

- **WHEN** the disc converts absolute MSF `00:02:00`
- **THEN** the result is LBA 0

#### Scenario: Invalid BCD

- **WHEN** a command supplies an MSF byte whose nibbles are not both decimal digits
- **THEN** the disc reports an invalid-parameter error rather than converting it

### Requirement: Sector reads expose the documented windows

For a 2352-byte sector the disc SHALL expose the 2048-byte user data window
(offset 24 for Mode 2 Form 1, offset 16 for Mode 1), the 4-byte header at
offset 12 and the 8-byte subheader at offset 16, and the whole sector minus its
12 sync bytes. For a 2048-byte ISO image it SHALL synthesize the header fields
from the LBA.

#### Scenario: Mode 2 user data

- **WHEN** a Mode 2 Form 1 sector at LBA 300 is read in 2048-byte mode
- **THEN** the returned bytes are the sector's bytes 24 through 2071

#### Scenario: Whole sector without sync

- **WHEN** the same sector is read in 2340-byte mode
- **THEN** the returned bytes are the sector's bytes 12 through 2351

#### Scenario: Mode 1 user data

- **WHEN** a Mode 1 sector is read in 2048-byte mode
- **THEN** the returned bytes are the sector's bytes 16 through 2063

#### Scenario: ISO header synthesis

- **WHEN** a 2048-byte ISO sector is read in whole-sector mode
- **THEN** the header contains the sector's BCD MSF and a data mode byte

### Requirement: Position lookup reports track, index, and MSF

Given a logical block address, the disc SHALL report the containing track, its
index, the position relative to that track's INDEX 01 in MSF, and the absolute
MSF, all in BCD. Positions at or beyond the lead-out SHALL report end of disc.

#### Scenario: Inside the first data track

- **WHEN** the position is 30 sectors past the start of track 1
- **THEN** the disc reports track 1, index 1, and matching relative and absolute MSF values

#### Scenario: Inside an audio track

- **WHEN** the position falls inside track 3
- **THEN** the disc reports track 3 and its index rather than a data-sector header

#### Scenario: Past the lead-out

- **WHEN** the position is at or beyond the lead-out
- **THEN** the disc reports end of disc

### Requirement: The license area identifies the disc region

The disc SHALL derive its region from the license string in sector 4. A line 2
beginning `Sony Computer Entertainment Amer` SHALL report America, `Euro` SHALL
report Europe, and `Inc.` SHALL report Japan. When the system area is absent
the disc SHALL report the default region supplied by the caller.

#### Scenario: American image

- **WHEN** sector 4 contains `Sony Computer Entertainment Amer ica`
- **THEN** the disc reports the America region

#### Scenario: Plain ISO fallback

- **WHEN** a 2048-byte ISO image has no system area
- **THEN** the disc reports the caller's default region

### Requirement: The boot executable is read from the ISO9660 volume

The disc layer SHALL locate the boot executable named by `SYSTEM.CNF` in the
mounted image and return its bytes. The lookup SHALL accept a `cdrom:` prefix,
`\` or `/` separators, any letter case, and the `;1` version suffix; SHALL read
the 2048-byte user window of Mode 1 and Mode 2 sectors and plain ISO sectors;
and SHALL copy only that executable.

#### Scenario: Standard volume

- **WHEN** a volume's `SYSTEM.CNF` contains `BOOT = cdrom:\SLUS_000.67;1` and that file exists
- **THEN** the lookup returns the file's bytes and name

#### Scenario: Path and case normalization

- **WHEN** the `BOOT` line uses lowercase, forward slashes, or a subdirectory
- **THEN** the lookup finds the same executable as the canonical uppercase path

#### Scenario: Missing configuration

- **WHEN** the volume has no `SYSTEM.CNF` or no `BOOT` line
- **THEN** the lookup fails with a diagnostic and returns no executable

#### Scenario: Missing executable

- **WHEN** the `BOOT` line names a file the volume does not contain
- **THEN** the lookup fails with a diagnostic and returns no executable

#### Scenario: Plain ISO image

- **WHEN** the image is a 2048-byte ISO with a standard volume
- **THEN** the lookup returns the same executable it would from a 2352-byte image
