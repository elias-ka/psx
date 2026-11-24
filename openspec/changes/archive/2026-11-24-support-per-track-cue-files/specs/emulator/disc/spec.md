# Spec Delta

## MODIFIED Requirements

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
