# Proposal

## Why

Common redump/Vimm-style rips split every track into its own BIN file, so a
14-track disc such as Ridge Racer (Europe) has 14 `FILE` entries. The v2 disc
loader caps a cue sheet at 8 files (`DISC_MAX_FILES`), so `psx2 --cd` fails with
`cue: too many files` before the disc is mounted. These per-track rips are the
default distribution format for PAL titles, so the limit blocks a whole class of
playable games.

## What Changes

- Raise the disc file table so a cue sheet may reference one BIN per track, up
  to the existing 99-track limit.
- Fix the track-end rule for per-track files: a track's end must not run past
  the end of its own mapped file. Today each middle track claims 150 extra
  sectors (the next file's INDEX 00 pregap), so reads at the tail of the track
  fail and CDDA playback stops about two seconds early. Clamp track ends to the
  track's file span, which also stops explicit `PREGAP` gaps from being
  attributed to the previous track.
- Cover per-track cue layouts in the existing disc parsing test, including
  sector reads inside every track's last sectors.
- Update the `emulator/disc` specification so the multi-file scenario names
  per-track files and the track table requirement defines the end rule.

Out of scope: cue sheet forms the loader already rejects (non-`BINARY` files,
`MODE1/1024`, `CDG`, compressed images), merging per-track rips into one image,
and any change to the CD-ROM command layer or the frozen v1 emulator.

Hardware reference: `ps1_docs/cdr/cdromformat.md` (sector layouts, pregap) and
`ps1_docs/cdr/cdromdrive.md` (track/index addressing used by seek and play).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/disc`: the loader must resolve any number of referenced files up to
  the track limit, and the track table must end each track at its own data
  boundary rather than at the next track's INDEX 01 position.

## Impact

- `src/v2/disc.h`: `DISC_MAX_FILES` bound and its relation to `DISC_MAX_TRACKS`.
- `src/v2/disc.cpp`: `FILE` acceptance, and the track end / lead-out
  computation in `disc_parse_cue`.
- `src/v2/disc.cpp` `disc_read_sector` consumers: CDDA playback
  (`cdrom_cdda_frame`) and `disc_position`/`disc_track_at` now see correct
  track bounds at the tail of each track.
- `src/v2/test_base.cpp`: `test_disc_cue` gains a per-track-file case.
- No arena or lifetime change: the file table grows by a few kilobytes inside
  the single `Disc` owned by `Machine`, and each entry is still a read-only
  `FileMap`.
