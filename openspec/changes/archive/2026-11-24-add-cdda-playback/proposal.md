# Proposal

## Why

Disc games now boot from their own `SYSTEM.CNF` executable, but their CD music
is silent. The CD-ROM `Play` command is not implemented, so it falls through to
an error, and the SPU stores its CD volume and I2SA enable bits without ever
mixing a CD frame. SotN, for example, has its soundtrack on an audio track and
currently plays only SPU sound effects.

## What Changes

- Implement `Play`, `Pause`, and `Stop` for CD-DA audio tracks in the CD-ROM:
  select the track, enter the `PLAYING` state, return the acknowledge, and stop
  at the track end or lead-out (with the auto-pause end cause when the mode bit
  is set).
- Add a CD-DA frame cursor that reads raw 2352-byte audio sectors and yields
  588 stereo frames per sector, pulled once per SPU output frame.
- Store and apply the CD-ROM ATV0..3 volume matrix (left-to-left, left-to-right,
  right-to-right, right-to-left) and honour `Mute`/`Demute`.
- Mix the CD frames into the SPU output: scaled by `AVOLL`/`AVOLR`, gated by
  `SPUCNT` bit 0 (I2SA input enable), summed after the voice main volume, and
  unaffected by the SPU enable and mute bits.
- Wire the CD-ROM frame source into the machine and cover the deterministic
  pieces with tests on a synthetic audio track.

Out of scope: XA-ADPCM decoding and real-time XA delivery, the CD-ROM sound
map, Play report interrupts, CD audio reverb (SPU reverb is not implemented),
CD-DA error correction, and CD audio capture buffers.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/cdrom`: adds audio-track playback, the CD-DA frame source, the
  ATV volume matrix, and mute/demute.
- `emulator/spu`: adds the CD audio input path, its volume and enable gating,
  and its placement in the output mix.

## Impact

- `src/v2/cdrom.h`, `src/v2/cdrom.cpp`: Play/Pause/Stop, the CD-DA cursor,
  ATV0..3, and mute state.
- `src/v2/spu.h`, `src/v2/spu.cpp`: a CD frame source, the CD volume/gate, and
  the summed output.
- `src/v2/machine.cpp`: connects the CD-ROM player to the SPU input.
- `src/v2/test_base.cpp`: synthetic audio-track playback, volume, mute, and
  SPU gating tests.
- Hardware references: `ps1_docs/cdr/cdromdrive.md` (Play, Setmode,
  Mute/Demute, ATV0..3), `ps1_docs/spu/soundprocessingunitspu.md` (AVOLL/AVOLR,
  I2SA input enable, CD audio output).
- No new dependency. The CD-DA cursor lives in the CD-ROM state; no audio
  buffers are allocated, and the existing host sink is unchanged.
