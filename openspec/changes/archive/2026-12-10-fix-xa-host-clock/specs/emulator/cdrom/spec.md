# Spec Delta

## MODIFIED Requirements

### Requirement: Real-time XA-ADPCM is decoded into the CD audio path

With `Setmode` bit 6 (XA-ADPCM) enabled, a Mode 2 real-time audio sector SHALL be decoded and supplied to the SPU CD input instead of the data port. Matching sectors SHALL be queued at delivery and decoded as the current sector's frames are exhausted. When `Setmode` bit 3 (filter) is enabled, a sector whose file or channel differs from `Setfilter` SHALL be skipped. `HSTS` bit 2 SHALL report while XA playback is active or queued sectors remain.

#### Scenario: Matching XA sector is decoded

- **WHEN** XA mode is enabled and a real-time audio sector matches the filter
- **THEN** its audio is supplied to the SPU CD input and no data-ready cause is posted

#### Scenario: Filter mismatch is skipped

- **WHEN** filtering is enabled and a real-time audio sector's file or channel differs from `Setfilter`
- **THEN** the sector produces no audio and no data-ready cause

#### Scenario: XA disabled delivers data

- **WHEN** `Setmode` bit 6 is clear and the sector is a real-time audio sector
- **THEN** the sector is delivered through the data port as before

#### Scenario: Playback status

- **WHEN** XA audio is playing or sectors are queued
- **THEN** `HSTS` bit 2 reads one and returns to zero when playback ends and the queue is drained

#### Scenario: Burst consumption crosses a sector boundary

- **WHEN** two matching XA sectors are delivered before any frames are consumed, and frames for both sectors are then requested in one burst
- **THEN** after the stream-start priming interval, the supplied frames are the first sector's frames followed by the second sector's, with no silence or skipped samples between them

## ADDED Requirements

### Requirement: Queued XA sectors play contiguously in delivery order

XA sectors SHALL be supplied to the SPU CD input contiguously and in delivery order, independently of how consumption is paced relative to guest cycles. Consumption pacing SHALL NOT affect which samples are supplied or their order.

#### Scenario: Interleaved delivery and consumption

- **WHEN** XA sectors are consumed at the guest-cycle pace (one sector delivered per sector consumed)
- **THEN** the supplied sector frames are identical and in the same order as consuming the same sectors in bursts after delivery

#### Scenario: Stream start primes one sector of lag

- **WHEN** the first XA sector is delivered to an idle CD input (no sector playing or queued)
- **THEN** the CD input supplies silence for one priming interval (2352 output frames) before the first sector's frames, and later sectors follow contiguously

#### Scenario: Consumption ahead of delivery

- **WHEN** the current sector is exhausted and no further sector has been delivered
- **THEN** the CD input supplies silence until the next matching sector is delivered, and that sector then plays from its first frame

### Requirement: XA queue overflow drops the oldest queued sector

The XA queue SHALL have a bounded depth. When a matching sector is delivered to a full queue, the oldest queued sector SHALL be dropped; the sector currently playing SHALL NOT be overwritten, and no silence SHALL be inserted at the drop point.

#### Scenario: Producer runs ahead of consumption

- **WHEN** more matching sectors are delivered than the queue depth while frames are rarely consumed, and consumption then resumes
- **THEN** playback continues from the current sector into the newest queued sectors, skipping only the dropped oldest queued sector

### Requirement: Stream transitions clear queued XA audio

Pausing, seeking, restarting a read, stopping playback, and resetting the decoder SHALL discard the currently playing XA sector's remainder and all queued XA sectors, so no audio from before the transition is supplied afterwards.

#### Scenario: Seek discards queued sectors

- **WHEN** XA sectors are queued and software seeks to a new position and starts a new read
- **THEN** the first supplied XA frames come from a sector delivered after the seek, not from the pre-seek queue

#### Scenario: Pause discards queued sectors

- **WHEN** XA sectors are queued and software sends `Pause`
- **THEN** no further frames from the queued sectors are supplied after the pause completes
