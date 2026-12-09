# Tasks

## 1. XA sector queue in the CD-ROM

- [x] 1.1 Add a templated `RingBuffer<T, Capacity>` container to `src/core/ring_buffer.h` (plain struct + `ring_clear`/`ring_push_drop_oldest`/`ring_pop_oldest` free functions) and hold `RingBuffer<DiscSector, CDROM_XA_QUEUE_SECTORS>` (`= 4`) in `Cdrom` (`src/emulator/cdrom.h`); verify `cmake --build --preset x64-windows-rel` still builds (struct is arena-owned and zero-initialized by `cdrom_reset`, so no allocation changes).
- [x] 1.2 In `cdrom_deliver_sector` (`src/emulator/cdrom.cpp`), enqueue a copy of the raw sector on a filter-matching XA delivery instead of decoding, dropping the oldest queued sector when the ring is full; keep position advancement, `last_data_lba`, and cause behavior unchanged. Verify with the existing `test_cdrom_xa_filter` checks (run `ctest --test-dir out/build/x64-windows -R psx --output-on-failure` after 1.4).
- [x] 1.3 Rework `cdrom_xa_frame` to pop and decode the oldest queued sector when the current buffer is exhausted, looping past zero-frame decodes; keep `xa_active` asserted while playing or queued so `HSTS` bit 2 semantics are preserved. Also fix the inverted `xa_step` resampling ratio in `cdrom_xa_decode` to `(rate<<16)/44100` so a full-rate stereo sector yields 2352 output frames. Verify `test_cdrom_xa_decode` still sees ADPBUSY after delivery and first sample 4096 on the first consumed frame, and the burst test in 2.1 sees the sector boundary at frame 2352.
- [x] 1.4 Add `cdrom_xa_clear()` and call it at every current `xa_active = false` site (decoder reset, Pause, Stop, Reset, ReadTOC, play/read seek completion) plus the plain-seek completion path in `cdrom_seek_complete`. Verify the full `psx_test` suite passes via `ctest --test-dir out/build/x64-windows -R psx --output-on-failure`.

## 2. Regression tests for queued XA playback

- [x] 2.1 Add a burst-consumption test next to `test_cdrom_xa_decode` in `src/tests/test_base.cpp`: deliver two matching XA sectors with distinct first samples (nibble 1 vs 2, filter 0) before consuming, then consume both sectors' frames in one burst and check no silence/skips at the boundary (frame 2352 equals the second sector's first sample) and samples match interleaved delivery/consumption. Verify the new test runs and passes in `psx_test`.
- [x] 2.2 Add an overflow test: deliver more matching sectors than the queue depth without consuming, then consume and check the oldest queued sector was dropped, the playing sector was not overwritten, and playback continues with no inserted silence. Verify in `psx_test`.
- [x] 2.3 Add clear-on-transition tests: queue a sector, then Pause (and separately seek + new read), and check no pre-transition frames are supplied afterwards and the first post-transition sector plays from its first frame. Verify in `psx_test`.

## 3. Debug schema and full verification

- [x] 3.1 Regenerate `src/platform/debug_state_schema.inc` with `tools/gen_debug_state.py` after the struct change; verify the diff is limited to the new `Cdrom` XA queue fields/indices and the build passes.
- [x] 3.2 Run the full build and suite: `cmake --preset x64-windows && cmake --build --preset x64-windows-rel && ctest --test-dir out/build/x64-windows -R psx --output-on-failure`; verify all registered suites pass (check which suites were gated on by present ROMs, per AGENTS.md).

## 4. Manual verification on the reported title

- [x] 4.1 Run the windowed build with Castlevania: Symphony of the Night (USA) and listen to the intro FMV (including the countryside text screen) and the title/menu music: verify no crackling/cut-offs; verify in-game SPU audio is unchanged; optionally confirm `--audio-stats` reports no new empty pushes or trims. Record the result on the change before archiving. (Verified by ear by the user across three iterations: crackle gone after queueing + step-ratio fix, residual phase ticks gone after stream-start priming, periodic pauses gone after restricting priming to stream start.)
- [x] 4.2 Run headless with `--trace-cd` for the same disc and spot-check that XA delivery pattern is unchanged (matching sectors every 8th disc sector, no data-ready cause for XA sectors, data sectors still DMA'd). Verify against the pre-change trace pattern.

## 5. Stream-start priming (residual phase gaps)

- [x] 5.1 Prime each XA stream: when a sector is enqueued to an idle CD input, insert `CDROM_XA_PRIME_FRAMES` (2352) of silence before the first pop (`xa_prime` in `Cdrom`, reset by `cdrom_xa_clear`); update `test_cdrom_xa_decode` and the burst/overflow/seek tests for the priming interval. Verify with `psx_test` and `ctest -R psx`.
- [x] 5.2 Restrict priming to stream start: track whether any sector has been popped since the last clear (`xa_started`) and only prime on the idle-to-queued transition before the first pop, so mid-stream catch-up does not insert a periodic ~53 ms pause; update the paced-consumption test (prime only before the first sector). Verify with `psx_test` and `ctest -R psx`.
