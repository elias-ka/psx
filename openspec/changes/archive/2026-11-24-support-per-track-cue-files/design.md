# Design

## Context

See `proposal.md` for motivation. The relevant current state is in
`src/v2/disc.cpp`:

- `disc_parse_cue` maps one `FileMap` per `FILE` entry into a fixed
  `DiscFile files[DISC_MAX_FILES]` array (`disc.h:50`) and rejects the ninth
  entry. `DISC_MAX_FILES` is 8 while `DISC_MAX_TRACKS` is 99.
- A `FILE` entry must be followed by at least one `TRACK` (`disc.cpp:253-258`,
  `disc.cpp:401-405`), so the number of files can never exceed the number of
  tracks.
- Track ends are assigned after the parse loop as the next track's
  `start_lba` (INDEX 01), or the lead-out for the last track
  (`disc.cpp:422-431`). `disc_read_sector` computes a sector offset from
  `track->file_offset + (lba - track->start_lba) * sector_size` and rejects
  reads past the mapped file (`disc.cpp:603-607`).

Per-track rips place a two-second INDEX 00 pregap at the start of each file, so
the next track's INDEX 01 sits 150 sectors past the previous file's end. With
the current end rule, every middle track claims 150 sectors it cannot read.

Hardware reference: `ps1_docs/cdr/cdromformat.md` (pregap, sector layout) and
`ps1_docs/cdr/cdromdrive.md` (track and index addressing).

## Goals / Non-Goals

**Goals:**

- Load cue sheets that reference one BIN per track, up to the existing track
  limit.
- Make every track's readable range a subset of its own mapped file, so CDDA
  playback and `disc_position` agree with the disc layout at track tails.
- Keep the change inside the disc layer: no new allocation strategy, no new
  state in `Cdrom`.

**Non-Goals:**

- Supporting cue forms the loader rejects today (non-`BINARY` files,
  `MODE1/1024`, compressed images).
- Modelling subchannel Q, index 2+ positions, or pregap timing beyond what
  seeking and playback already use.
- Changing the CD-ROM command layer, the frozen v1 emulator, or the lead-out
  formula.

## Decisions

### File table bound equals the track bound

Set `DISC_MAX_FILES = DISC_MAX_TRACKS` (99). Since every file must own a track,
99 is a hard upper bound for a valid cue and no separate limit is needed.

Alternatives considered:

- *Lazily open one file at a time with a small cache.* Rejected: the disc needs
  every file's size to assign base LBAs and the lead-out, so each file would
  still be opened once during load; a cache would add error handling and host
  I/O to the CD read path without reducing the peak handle count below one.
- *Ignore `FILE` entries past a small limit.* Rejected: the track table and
  lead-out would be wrong, and the spec requires every referenced file to be
  resolved.

Layout: `DiscFile` stays `{ FileMap map; u32 sector_size; }`. On x64 that is 40
bytes, so `files[99]` is about 3.9 KB. `Disc` keeps living inside `Cdrom` inside
the single `Machine` (arena-owned), so the disc struct grows by roughly 3.7 KB
and no per-access allocation appears. The mappings themselves are still
`file_map` results, not arena memory; they are released by `disc_unload`
(`disc.cpp:209-215`), which `main` calls after the machine is done.

Keeping whole-file mappings is also what keeps the change small: playback of
one music track no longer has to touch a second file.

### Clamp track ends to the track's remaining file sectors

After the parse loop, compute each track's end as:

```
file            = files[track.file_index]
remaining       = (map.size - track.file_offset) / file.sector_size
file_end_lba    = track.start_lba + remaining
end             = min(next_track.start_lba, file_end_lba)
```

The last track uses the lead-out in place of the next start. This needs no new
per-file fields: `file_offset` already holds the INDEX 01 byte offset and
`start_lba` its LBA, so the file's last sector is derivable from data the parser
already records.

Why min instead of switching entirely to INDEX 00 based ends: for single-file
cues the next track's INDEX 01 lies inside the same file, so `min` keeps
today's boundaries and the existing tests; for per-track cues the file end wins
and removes the 150-sector overrun.

Alternatives considered:

- *End each track at the next track's INDEX 00.* Rejected: it changes
  same-file cue boundaries and leaves pregap LBAs outside every track even when
  the bytes are present in the same file, which is a behavior change beyond the
  bug being fixed.
- *End each track at its file's end, ignoring the next start.* Rejected: breaks
  multi-track single-file cues, where one file legitimately holds several
  tracks.

Consequence: with an explicit `PREGAP` directive the gap sectors are no longer
attributed to the preceding track. They were unreadable before this change too
(the gap shifts the next file's base but has no bytes anywhere), so this is not
a regression; `disc_track_at` reports no track in the gap and reads there end
the transfer, matching "no data".

### Lead-out stays file-based

`lead_out_lba` remains the last file's end plus any trailing pregap
(`disc.cpp:407-408`), which also equals the clamped end of the final track for
per-track rips. Keeping the formula avoids shifting the lead-out of existing
single-file images.

## Risks / Trade-offs

- [99 mapped files per disc] → Windows and POSIX handle/mapping limits are far
  above 99; typical images use at most one file per track. `disc_unload`
  already loops over `file_count`.
- [Clamped ends change `disc_track_at` in gaps] → Reads in a virtual pregap
  already failed before; position lookups there now report no track instead of
  the previous track, which matches the absence of bytes.
- [No hardware truth for pregap ownership at HLE level] → We follow the cue
  sheet's INDEX positions and keep the existing lead-out rule; accurate
  subchannel Q reporting remains out of scope.
- [No test covers per-track files today] → The existing disc test writes all 14
  tracks into one file. The tasks add a per-track case that reads the last
  sector of a middle track, which fails today.

## Migration Plan

Not applicable: single user-facing behavior change in the disc loader, no
persisted state. Rollback is reverting the disc changes; nothing depends on the
new struct size.
