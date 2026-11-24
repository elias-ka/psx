# Tasks

## 1. Sink contract and SPU advance helper

- [x] 1.1 Extend `SpuAudioSink` in `src/v2/spu.h` with an optional
      `SpuQueuedFn queued` that returns pending frames in 44.1 kHz input units.
      Keep `push == nullptr` as the discard path and `queued == nullptr` as "no
      host clock". Verify `psx2_test` builds and passes with both callbacks
      null.
- [x] 1.2 Add `spu_advance_frames(Spu*, u32 frames)` in `src/v2/spu.cpp` that
      advances `frames * SPU_SAMPLE_CYCLES` and flushes the stage. Verify in 2.4
      that the requested frame count matches the delivered frame count exactly
      and that the stage is empty afterward.
- [x] 1.3 Record a pre-change audio baseline before switching any clock:
      `psx2_test_spu --manifest roms/tests/spu_audio_tests.txt --dump-wav out/audio/baseline`
      and save the SHA-256 of each WAV for the comparison in 5.2.

## 2. Machine clock mode

- [x] 2.1 Add `SpuClock { Cycle, Host }` and `machine_set_spu_clock` to
      `src/v2/machine.{h,cpp}`. The setter clears `spu.cycle_accum` and is
      called before the first field. Verify `psx2_test` still passes with the
      default `Cycle`.
- [x] 2.2 In host mode, exclude the SPU from `machine_deadlines`, skip
      `spu_step` in `machine_step`, and skip `machine_service_spu` in
      `machine_service_due`. Verify a host-clock `machine_run` produces no
      frames on its own and never stops for a sample boundary.
- [x] 2.3 Add `machine_audio_sync(Machine*, u32 frames)` that asserts host mode
      and calls `spu_advance_frames`. Verify in 2.4 that a 2205-frame sync
      delivers 2205 frames while the CPU cycle count is unchanged.
- [x] 2.4 Add a `test_machine_host_clock` case to `src/v2/test_base.cpp` that
      covers only the clock contract: cycle mode produces by cycles, host mode
      produces nothing during a run and exactly the requested count after a
      sync. Verify `ctest --test-dir out/build/x64-windows -R psx2_base
      --output-on-failure`.

## 3. Frontend target, top-up, and accounting

- [x] 3.1 In `src/v2/frontend_sdl.cpp`, replace the prefill with three fields
      (2205 frames) of silence, written in stage-sized chunks, and add the
      target (2205) and maximum (4410) constants. Verify the build and that a
      windowed run starts with `SDL_GetAudioStreamQueued` at or near the target.
- [x] 3.2 Add `frontend_audio_wanted(Frontend*)` that converts queued bytes to
      input frames, trims above the maximum, and returns
      `max(2205 - queued, 0)`. Return 0 when no device is open. Verify with a
      debug print that a real-time run asks for about one field per iteration.
- [x] 3.3 Call `frontend_audio_wanted` and `machine_audio_sync` at the top of
      the windowed loop in `src/v2/main.cpp`, then set the clock from whether
      the frontend installed a queue query. `--headless`, `--no-audio`, and the
      runners must stay on `Cycle`. Verify the SCE boot and PlaySong produce
      sound with the new path.
- [x] 3.4 Add the `AudioStats` counters to `Frontend` (minimum and maximum
      depth, delivered frames, empty-queue pushes, trims and trimmed frames),
      update `frontend_audio_push` to record them, and add `--audio-stats` to
      the CLI usage. Verify a one-minute 1x run reports a depth near the target,
      zero empty-queue pushes, and zero trims.

## 4. Headless coverage of the host clock

- [x] 4.1 Add `--host-clock` to `psx2_test_spu`: a synthetic consumer that keeps
      a virtual queue seeded at 2205 frames, removes one frame per 768 emulated
      cycles, and drives `machine_audio_sync` with the deficit. Verify the
      capture length is at least `frames` in the manifest entry and the PASS
      criteria still hold.
- [x] 4.2 Add a `psx2_spu_host_clock` ctest entry that runs the same manifest
      with `--host-clock`. Verify `ctest --test-dir out/build/x64-windows -R
      psx2_spu --output-on-failure` passes both entries.

## 5. Verification

- [x] 5.1 Build `psx2`, `psx2_test`, `psx2_test_cpu`, `psx2_test_peterlemon`,
      and `psx2_test_spu` with the `x64-windows-rel` preset, then run the full
      `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`
      suite and confirm every test passes.
- [x] 5.2 Re-capture the SPU WAVs and compare SHA-256 with the 1.3 baseline;
      cycle-mode captures must be byte-identical.
- [x] 5.3 Run the PeterLemon CPU suite with
      `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt` and
      confirm no regressions from the scheduler change.
- [x] 5.4 Live-check PlaySong and the SCE boot with `--audio-stats`: no
      empty-queue pushes after the first second, depth within one field of the
      target, and no trims on a 1x workload. Record the observed numbers in
      `design.md` or `BENCHMARK.md`.
- [x] 5.5 Profile the Stereo workload before and after with `psx2_bench
      --profile` and record the SPU share. If the host clock pushes it further
      below real time, note the finding and leave the workload out of the
      acceptance criteria.
- [ ] 5.6 Confirm the drag behavior and document it: a drag longer than the
      three-field buffer still mutes, and the queue returns to target after
      release. Verify by dragging for ~50 ms and ~1 s.

## Workflow follow-up

- Archive the change after the review requirements are satisfied.
- Confirm the archived `platform/host-audio`, `emulator/spu`, and
  `emulator/machine` specs match the implemented constants and behavior.
