# Proposal

## Why

XA-ADPCM music crackles and is constantly cut off in the windowed run (e.g. Castlevania: Symphony of the Night intro FMV, countryside text screen, and menu music), while in-game SPU-voice audio is clean. XA sectors are decoded at delivery into a single buffer (`cdrom_xa_decode`), but in host-clock mode the SPU generates frames in bursts before each field (`machine_audio_sync` in `session_run`) with no guest time passing in between. A burst that crosses a sector boundary before the guest has delivered the next sector inserts silence, or the next delivery overwrites the unconsumed tail of the current sector — a defect every ~53 ms. In cycle-clock mode the rates match exactly (8 disc sectors at double speed = 2352 output frames), which is why only the host-clock run is affected.

## What Changes

- XA sectors matched by the filter are queued at delivery time instead of being decoded immediately into the single playback buffer.
- XA frames are decoded on consumption: when the current sector is exhausted, the oldest queued sector is decoded and playback continues, so host-clock bursts crossing sector boundaries neither insert silence nor skip audio.
- The queue has a bounded depth; when it fills (consumption stalled while the guest keeps delivering), the oldest queued sector is dropped rather than stalling delivery or overwriting the sector currently playing.
- Seek, Pause, Init/Stop, Play, read restart, and reset clear queued XA sectors so stale audio from before the transition is never played.
- `HSTS` bit 2 ("XA playing") continues to report active while a decoded sector is playing or queued sectors remain.

Out of scope: XA resampling quality (linear interpolation vs the documented 25-point zigzag, `ps1_docs/cdr/cdromformat.md`), 8-bit XA decoding, the host-clock burst model in `session_run`/`frontend_audio_wanted`, and CDDA playback (already pull-based and unaffected).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/cdrom`: the real-time XA-ADPCM requirement changes from decode-at-delivery to queued-at-delivery / decoded-on-consumption, with new scenarios for host-clock burst consumption across sector boundaries, queue overflow, and clearing on seek/pause.

## Impact

- Affected subsystem: CD-ROM XA path (`src/emulator/cdrom.cpp`, `src/emulator/cdrom.h`). No SPU, DMA, session, or frontend changes.
- Hardware reference: `ps1_docs/cdr/cdromformat.md` (XA interleave 1/8 at double speed, ADPCM sector layout) and `ps1_docs/cdr/cdromdrive.md` (filtering/delivery, ADPBUSY status).
- Tests: extend `test_cdrom_xa_decode`/`test_cdrom_xa_filter` patterns in `src/tests/test_base.cpp` with burst-consumption, overflow, and clear-on-transition cases; verify with the `psx_test` suite and a manual SotN intro-FMV/menu listen in the windowed build.
