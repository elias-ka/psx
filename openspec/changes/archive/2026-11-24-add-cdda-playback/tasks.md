# Tasks

## 1. CD-ROM playback state

- [x] 1.1 Implement `Play` with a track number: select an audio track, set the
      playing and status bits, stop data reading, and acknowledge. Reject a data
      track with an error. Verify with a synthetic mixed-mode disc that Play on
      track 2 reports PLAYING and Play on track 1 reports an error.
- [x] 1.2 Make `Pause`, `Stop`, `SeekL/P`, and `ReadN/S` stop playback and clear
      the playing bit. Verify each command leaves the drive not playing.

## 2. CD-DA frame source

- [x] 2.1 Add the sector cursor and frame pull: a 2352-byte audio sector yields
      588 ordered frames, then the next sector. Verify frame order and the
      sector boundary with known samples.
- [x] 2.2 Stop at the track end or lead-out and report the end cause when mode
      bit 1 is set. Verify silence after the last frame and the auto-pause cause.

## 3. Volume and mute

- [x] 3.1 Store ATV0..3 from the bank 2/3 writes and apply the matrix per frame;
      default to unity until written. Verify pass-through, swapped channels, and
      one-sided scaling.
- [x] 3.2 Implement Mute/Demute as a playback-independent flag with an
      acknowledge. Verify silent frames during mute and restored frames after
      Demute.

## 4. SPU CD input

- [x] 4.1 Add the CD frame source to the SPU and mix it after the voice main
      volume, scaled by `AVOLL`/`AVOLR`, gated by `SPUCNT` bit 0, and outside the
      enable/mute branch. Verify CD audio with the SPU disabled, silence with
      the gate off, half-volume scaling, and summing with a voice.
- [x] 4.2 Wire the machine's CD-ROM to the SPU source and reset the CD state on
      machine reset. Verify `psx2_test` passes.

## 5. Verification

- [x] 5.1 Build `psx2`, `psx2_test`, `psx2_test_cpu`, `psx2_test_peterlemon`,
      and `psx2_test_spu` and run
      `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`.
- [x] 5.2 Boot SotN from the cue and record the result: its in-game music is
      XA (`SD/XA_STR1.`, `XA/DRACULAX.CCS`), the only CDDA track is the ~4:13
      `SD/CD1.DA`, and no `Play` appears during the intro. CDDA is verified by
      the synthetic track test; XA remains SotN's gap. Also note that
      `AVOL`/`ATV` defaults are only exercised by the synthetic test.
- [x] 5.3 Re-capture the cycle-mode SPU WAVs and compare SHA-256 with the
      previous baseline; no disc means CD audio must not change them.

## Workflow follow-up

- Archive the change after the review requirements are satisfied.
- XA-ADPCM playback and the sound map remain a separate follow-up.
