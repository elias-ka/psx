# Design

## Context

See proposal.md for motivation. Current state, all in `src/emulator/cdrom.cpp`:

- `cdrom_deliver_sector` (line 1136) decodes a filter-matching real-time XA sector immediately via `cdrom_xa_decode` (line 1068), which overwrites the single `xa_left`/`xa_right` buffers and resets `xa_phase`.
- `cdrom_xa_frame` (line 1110) consumes from that buffer and returns silence once exhausted; it is called from `cdrom_cdda_frame` (line 1253) per SPU output frame, and from `spu_sample_tick` regardless of the I2SA enable.
- `xa_active` gates `HSTS` bit 2 (ADPBUSY, line 81) and is cleared at: decoder reset (278), play/read seek completion (492, 507), Pause (785), Stop (804), Reset command (833), ReadTOC (932). Plain SeekL/SeekP completion does not clear it.
- CDDA is unaffected by the same race because `cdrom_cdda_frame` reads the next disc sector on demand when the current one is exhausted (pull model, line 1264).

Constraints from the project: no exceptions/RTTI, arena-owned data, plain structs and free functions, and the scheduled/host-clock paths must keep producing identical guest-visible sector delivery (causes, `position_lba`, filter drops) — only XA frame supply timing changes.

## Goals / Non-Goals

**Goals:**

- XA frame supply becomes independent of consumption pacing: sectors play contiguously in delivery order whether frames are generated at guest-cycle pace or in host-clock bursts.
- Preserve all guest-visible delivery behavior: filter matching/dropping, data-ready causes, sector position advancement, ADPCM predictor continuity (`xa_old`/`xa_older`) across sectors, mute/ATV handling, and ADPBUSY reporting.

**Non-Goals:**

- Changing the host-clock burst model (`session_run`, `frontend_audio_wanted`) or the SPU.
- Fixing XA resampling quality (linear vs documented 25-point zigzag) or adding 8-bit XA decode.
- Modeling the real controller's internal sector-buffer ring; this is an emulator-side decoupling buffer (see Risks).

## Decisions

**Decision: queue raw sectors at delivery, decode on consumption.**
`cdrom_deliver_sector` keeps its current filter/position/cause logic, but on a matching XA sector it copies the 2352-byte raw sector into the queue instead of decoding. `cdrom_xa_frame` pops and decodes the oldest queued sector only when the current buffer is exhausted (looping past zero-frame decodes such as 8-bit sectors, preserving today's silence for them). Decoder logic (`cdrom_xa_decode`/`xa_decode_block`) is reused, taking the queued sector as input, so sample values, predictor continuity, and mono/stereo/rate handling are identical — only *when* decode happens moves. One exception found while writing the burst test: `xa_step` was `(44100<<16)/rate`, advancing the input index by more than one sample per output frame (a stereo sector exhausted in 1728 frames at 1.36× speed instead of 2352 at realtime). It becomes `(rate<<16)/44100` per `ps1_docs/cdr/cdromformat.md` (37800/18900 Hz input resampled to 44100 Hz), so a full-rate stereo sector yields exactly 2352 output frames and a mono sector 4704.

**Decision: a shared templated ring buffer holding 4 sectors inside `Cdrom`.**
A small header-only `RingBuffer<T, Capacity>` in `src/core/ring_buffer.h` (plain struct of `items`/`head`/`count` plus free functions `ring_clear`, `ring_push_drop_oldest`, `ring_pop_oldest`) owns the index math once instead of per-device copies; templates are used here because they meaningfully avoid duplication in a custom container. `Cdrom` holds one instance next to `xa_left`/`xa_right`:

- `RingBuffer<DiscSector, CDROM_XA_QUEUE_SECTORS> xa_queue;` with `CDROM_XA_QUEUE_SECTORS = 4` (4 × 2352 bytes of payload).

The element is the existing `DiscSector` struct (assignable; only `raw` is read by the XA decoder), so delivery enqueues the sector it already read with no extra copy type. The debug-schema generator classifies the templated field as an unknown/excluded field (storage not mirrored), which is acceptable for queue contents.

Lifetime/memory: `Cdrom` lives in the machine's persistent arena (`machine_create`); `cdrom_reset` already zero-initializes the whole struct, so the ring starts empty with no allocator changes. Sectors are copied at enqueue, so no pointers into disc mappings or caller buffers are retained.

Depth rationale: nominal production is 1 sector per 53.3 ms of guest time; the largest normal consumption burst is the 2205-frame host queue target (50 ms), which can cross at most one sector boundary. Depth 4 (~213 ms) absorbs SDL drain lumpiness and pacing jitter with margin, at ~9.4 KiB.

Alternative considered: double-buffering decoded sectors (2 buffers). Rejected: a recovery burst after a queue drain can cross more than one boundary, and it keeps decode-at-delivery, so a sector delivered early still overwrites its predecessor's buffer.

Alternative considered: generating audio in smaller slices inside the field (split `machine_run`/`machine_audio_sync`). Rejected: invasive session/machine API change to fix one device; the host-audio spec's burst-at-field-boundary model stays.

**Decision: prime each XA stream by one sector of lag.**
Queueing fixes overwrite/skip, but consumption can still be phase-*ahead* of production: at stream start the first burst may cross the first sector boundary before the second sector's delivery time in guest cycles, inserting a short silence (simulation: up to ~76 gaps/min depending on start phase). When the first sector of a stream is enqueued to an idle CD input (buffer exhausted, queue empty, nothing popped since the last clear), `xa_prime` is set to one full-rate sector of output frames (2352); `cdrom_xa_frame` returns silence while priming and only then pops the first sector. Consumption thereafter lags production by more than the largest host-clock burst (2205 frames), so the next sector is always delivered before it is needed. Cost: ~53 ms XA start latency per stream start. Mid-stream idle enqueues (consumption caught up, then a delivery) do **not** re-prime — the queued sector itself provides the lag, and re-priming would insert a spurious ~53 ms pause, which is exactly what a first implementation did before this was narrowed to stream start only. Alternatives: a deeper queue alone does not help (production-behind-consumption is a phase problem, not a capacity problem); splitting the field run was already rejected above.

**Decision: overflow drops the oldest queued sector.**
When the ring is full at delivery, drop the oldest *queued* sector (advance head, decrement count, then enqueue). The currently playing decoded buffer is never overwritten. This converts a pathological stall (consumption stopped >213 ms while the guest kept delivering) into one skipped sector instead of inserted silence or a stalled read.

**Decision: one clear helper at every stream-transition site.**
Add `cdrom_xa_clear()` (empties the queue and deactivates XA playback) and call it at every current `xa_active = false` site listed above, plus the plain-seek completion path in `cdrom_seek_complete` (currently missing; required by the spec's seek scenario). `cdrom_reset_decoder` covers decoder reset; machine reset is covered by struct zero-init.

**Decision: `xa_active` means "playing or queued".**
Enqueue sets it; it clears only when the decoded buffer is exhausted and the queue is empty, or via `cdrom_xa_clear`. This preserves the existing test expectation that ADPBUSY asserts right after delivery and the spec's playback-status scenario. After a read simply stops (no Pause/seek), ADPBUSY can now stay asserted while the queue drains (≤213 ms) — accepted, see Risks.

**Decision: regenerate the debug schema.**
`src/platform/debug_state_schema.inc` is generated by `tools/gen_debug_state.py` from the device structs; after adding fields to `Cdrom`, re-run the generator rather than hand-editing offsets.

## Risks / Trade-offs

- [Real hardware buffer behavior is undocumented] → `ps1_docs/cdr/cdromformat.md` notes the controller overwrites IC303 entries roughly every eight sectors; our queue depth/drop policy is an emulator approximation chosen for continuity under decoupled clocks, not a hardware claim. Guest-visible delivery timing is unchanged, so this only affects XA audio under host-clock pacing.
- [ADPBUSY may outlast the last delivery by up to ~213 ms] → bounded by queue depth; clears immediately on Pause/seek/stop/reset. Acceptable for a high-level emulator; test ROMs checking exact bit timing could notice, none are known for XA drain timing.
- [Overflow drop-oldest loses 53 ms of audio] → only reachable if consumption stalls for >213 ms while guest time advances (device stall/window drag). Preferable to today's behavior (silence gaps or overwritten tails on every sector).
- [Cycle-clock runs change decode timing, not output] → in cycle mode delivery and consumption are already in lockstep; decoding one sector later within the same frame sequence produces identical samples. Regression coverage: existing `test_cdrom_xa_decode` first-sample expectation (4096) must still hold on the first consumed frame.

## Migration Plan

No migration: no save format, config, or spec-visible API changes beyond the delta spec. Ships as one change to `cdrom.cpp`/`cdrom.h` plus regenerated debug schema and tests; revert is a single-commit rollback.
