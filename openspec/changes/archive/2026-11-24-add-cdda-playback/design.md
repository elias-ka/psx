# Design

## Context

See `proposal.md` for motivation. Current state that shapes the approach:

- `Play` (03h) is named but not executed; `playing` is never set by playback.
  `Pause` and `Stop` already clear it, and Seek/Read commands stop it.
- Audio tracks in the disc image are raw 2352-byte sectors: 588 signed 16-bit
  stereo frames in playback order.
- The CD-ROM's ATV0..3 matrix registers and the Mute/Demute state are not
  stored.
- The SPU stores `AVOLL`/`AVOLR` and `SPUCNT` bit 0 but never reads them. The
  voice mix is zeroed when the SPU enable or mute bit is clear.
- `spu_sample_tick` is the one place that produces an output frame. In windowed
  runs it is driven by the host audio clock; in headless runs by the cycle
  clock.
- Real-time XA sectors are deliberately dropped and are out of scope.

## Goals / Non-Goals

**Goals:**

- `Play` on an audio track produces that track's music in both windowed and
  headless runs.
- CD frames are pulled at exactly the output frame rate, independent of CPU
  speed.
- The CD-ROM matrix, Mute/Demute, SPU CD volume, and I2SA enable all behave as
  documented.
- The path is testable without a real game.

**Non-Goals:**

- XA-ADPCM decode, sound-map playback, or anything that needs the XA decoder.
- Play report interrupts, CD audio reverb, capture buffers, or error
  correction beyond what the image already contains.
- Double-speed CDDA pitch changes: CD-DA is always 44.1 kHz.
- Changing the host sink, the audio queue, or the worker loop.

## Decisions

### Pull one CD frame from the SPU sample tick

Add a small CD source to the SPU:

```cpp
struct SpuCdSource {
    void (*frame)(void* ctx, s16* left, s16* right);
    void* ctx;
};
```

The machine points it at the CD-ROM. `spu_sample_tick` calls it once per output
frame while I2SA is enabled, and the CD-ROM advances its own sector cursor.

Alternative considered: fill a ring buffer from `cdrom_step` (CPU cycles) and
drain it from the SPU. That makes the music slow down and drop in pitch whenever
the emulator is below real time, which is exactly the failure the host audio
clock was introduced to avoid. The pull model makes CDDA real-time in windowed
runs and emulated-time in deterministic captures, which matches the SPU.

### Play is a separate cursor from data reading

`Play` selects the audio track, sets `position_lba` to its start, clears
`reading`, sets `playing` and `CDROM_STAT_PLAYING`, and acknowledges. A frame
request reads `position_lba`'s raw sector into a 2352-byte staging buffer,
returns frame `cdda_frame`, and advances the sector when the 588th frame is
taken. At the track end or lead-out, `playing` clears; with mode bit 1 set, the
drive reports the end cause.

`Pause`, `Stop`, `SeekL/P`, and `ReadN/S` stop playback, matching the existing
state transitions. Playback does not use the data-sector timer or the data
FIFO.

### Two volume stages, mixed after the voice main volume

The CD-ROM applies the ATV matrix first:

```
out_l = (l * ATV0 + r * ATV3) >> 15
out_r = (r * ATV2 + l * ATV1) >> 15
```

The SPU then scales by `AVOLL`/`AVOLR` and adds the result to the voice output
after the main volume, outside the enable/mute branch:

```
out = voices * main_volume + cd * cd_volume
```

The documentation says the SPU enable and mute bits do not affect CD audio,
which is why the CD term is not inside that branch. I2SA bit 0 gates the whole
CD term; a clear bit contributes nothing.

The ATV matrix defaults to unity so a game that never calls `CdMix` still has
audible music. `AVOLL`/`AVOLR` keep their documented reset value; the BIOS shell
normally sets them, but our sideload skips part of that setup. If SotN is silent
once the path works, the first thing to check is whether the game writes AVOL
and ATV; a full-volume startup default is the fallback and will be recorded as
an HLE choice.

Alternative considered: mix CD audio in the machine after the SPU produces a
frame. The volume/gate registers live in the SPU, and the per-frame tick is
there; keeping the mix in the SPU avoids a second audio path.

### Mute is playback-independent

`Mute` sets a flag that makes the frame source return zero; playback state and
position keep advancing. `Demute` clears it. This is separate from the SPU
enable/mute bits, which do not touch CD audio.

## Data Layout and Lifetime

- `Cdrom` gains `cdda_lba`, `cdda_frame`, `cdda_buffer[2352]`, `playing`,
  `cdda_muted`, and `atv[4]` (s16 volumes). It already owns the disc.
- `Spu` gains a `SpuCdSource cd_source` field. `machine_create` sets it to a
  machine callback over `machine->cdrom`.
- No allocation. The 2352-byte staging buffer lives in the CD-ROM state; the
  CD frames are consumed immediately.
- Reset: playback stops, mute clears, ATV returns to unity, and the cursor
  resets.

## Timing and Accuracy

- One frame per output frame gives 44.1 kHz playback in both clock modes.
- Raw CD samples are passed through with no interpolation, dithering, or error
  correction.
- Volume math is 15-bit fixed point, matching the SPU's other volumes.
- The seek delay before Play is not modelled; playback starts on the
  acknowledge. Games that rely on the seek IRQ still see the acknowledge.
- XA sectors remain dropped, so XA voice/music stays silent.

## Risks / Trade-offs

- **Games whose music is XA.** → Silent until the XA follow-up; documented.
- **Games that wait for Play report interrupts.** → Out of scope; they may not
  advance a track timer, but playback works.
- **Volume defaults.** → ATV unity and the SPU reset value; verify SotN's writes
  and add a default only if needed.
- **Play during a data read.** → Data delivery stops, matching the drive's
  single playback engine.
- **A game that writes ATV with a non-unity matrix.** → Supported; the matrix
  is applied per frame.

## Migration Plan

1. Add Play/Pause/Stop state and the frame cursor with tests.
2. Add ATV and mute with tests.
3. Add the SPU CD source, gating, and mix with tests.
4. Wire the machine and verify SotN's Track 2 music.
5. Run the full suite and the WAV hash check; rollback is one commit.

## Open Questions

None that change the approach. Whether the game writes AVOL/ATV is settled by
the SotN check, and the fallback is a startup default rather than a design
change.
