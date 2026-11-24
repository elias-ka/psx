# Tasks

## 1. Accept one file per track

- [x] 1.1 Raise the disc file table bound to the track bound in `src/v2/disc.h` (`DISC_MAX_FILES = DISC_MAX_TRACKS`) and note in the comment why files cannot exceed tracks; verify `cmake --build --preset x64-windows-rel --target psx2 psx2_test` succeeds
- [x] 1.2 Confirm a 14-entry per-track cue now parses by loading the Ridge Racer (Europe) cue with `psx2 roms\SCPH1001.BIN --cd "<cue path>" --scale 2` and checking the load error is gone

## 2. Clamp track ends to their file

- [x] 2.1 Change the post-parse track end computation in `disc_parse_cue` to `min(next start, track start + remaining sectors in that track's file)` while keeping the lead-out formula, per `design.md`; verify the existing `test_disc_cue` expectations still pass
- [x] 2.2 Extend `test_disc_cue` in `src/v2/test_base.cpp` with a per-track-file cue (14 `FILE` entries, each audio track with INDEX 00 at 00:00:00 and INDEX 01 at 00:02:00) and assert the middle track's last sector reads successfully and no track end exceeds its file; verify with `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`
- [x] 2.3 Add a `PREGAP` case to `test_disc_cue` showing the preceding track ends at its own last sector rather than spanning the gap; verify the same `ctest` command passes

## 3. Verify against the reported disc

- [ ] 3.1 Run `psx2 --cd` with the Ridge Racer (Europe) cue and confirm the game reaches its title screen or first rendered frame; record the observed progress in the change
- [ ] 3.2 Confirm CDDA playback of a middle track (for example track 2) reaches its final sector without ending early, using the existing `[cd] sector` trace or an audible check; record which track was played
- [x] 3.3 Re-run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` and `./out/build/x64-windows/src/v2/psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt` to confirm no regression

## Workflow follow-up

- Archive the change after the disc behavior is validated against the game and tests pass.

## Validation notes

- 2026-11-24: `psx2 roms/SCPH1001.BIN --cd "<Ridge Racer (Europe).cue>"` mounts the
  disc and reports `disc boot: SCES_000.01`, then prints the PS-X kernel banner
  and `sideloaded EXE at entry 80040838`.
- A direct disc probe against the real cue reports 14 files, 14 tracks, lead-out
  LBA 198802 (`44:12:52`), and every track's last sector readable with no sector
  past a track end.
- After the sideload the game loops `CD_init` / `CD_cw:(CdlNop) timeout
  Sync=NoIntr, Ready=NoIntr`; windowed frames stay black at 25 s and 50 s and no
  tag dump appears at field 120, so tasks 3.1 and 3.2 (title screen, CDDA
  playback) are blocked on a CD-ROM device-handshake issue, not on disc loading.
