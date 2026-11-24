# Design

## Context

See `proposal.md` for motivation. Current state that shapes the approach:

- The SPU is clocked by emulated CPU cycles. `spu_step` accumulates cycles and
  emits one frame per 768, and `machine_run` treats the next sample boundary as
  a device deadline ([machine.cpp](../../../src/v2/machine.cpp),
  `machine_deadlines`). One frame is 768 cycles of emulated time at 44.1 kHz
  (`ps1_docs/spu/soundprocessingunitspu.md`).
- Frames are staged 256 at a time and pushed by `spu_flush` into an
  `SpuAudioSink` owned by the host frontend
  ([spu.h](../../../src/v2/spu.h)). The host wraps an SDL stream.
- The windowed loop runs exactly one emulated field per presented field and
  sleeps to the field deadline. Audio production therefore equals consumption on
  average, and the only buffer is the one-time prefill.
- Headless runners use the same cycle-clocked path and capture to WAV. Their
  output is the reference for synthesized audio and must not change.

The host layer already trims a queue above 16 KiB and drops it in slices, but it
has no target, no feedback, and no accounting, so a field that runs long
permanently lowers the queue instead of being repaid.

## Goals / Non-Goals

**Goals:**

- Windowed playback produces audio at the device's rate regardless of per-field
  emulation time.
- A late field becomes a temporary deficit that the next fields repay.
- The new path is observable: queue depth, empty-queue pushes, and trims.
- Headless runs and WAV captures stay cycle-clocked and byte-identical.

**Non-Goals:**

- Keeping audio alive while the main thread is blocked (window drag, modal OS
  loop). A threaded producer remains out of scope.
- Fixing SPU mixer throughput. If the mixer cannot sustain 44.1 kHz, audio still
  drops; that is a separate performance problem.
- Reverb, SPU IRQ9, capture buffers, CDDA, resampling, or dynamic rate control.
- Sample-accurate SPU register timing.

## Decisions

### An explicit clock mode on the machine

Add `SpuClock { Cycle, Host }` to the machine, selected before the first field.
`Cycle` keeps today's behavior. `Host` removes the SPU from the deadline set and
advances it only by an explicit per-field request.

Alternative: infer the mode from `sink->queued != nullptr` on every step. That
hides a scheduling decision inside the device and makes the "no SPU deadline"
case impossible to test without a live device. An explicit field is cheaper and
readable.

The machine owns the mode; the SPU only needs a frames-based advance helper:

```cpp
void spu_advance_frames(Spu* spu, u32 frames); // spu_step(frames * 768) + spu_flush
void machine_set_spu_clock(Machine* machine, SpuClock clock);
void machine_audio_sync(Machine* machine, u32 frames);
```

`machine_audio_sync` asserts that the host clock is selected; the caller gates
on the mode, so a cycle-mode run never reaches it. `machine_set_spu_clock(Host)`
clears `spu.cycle_accum`, since the remainder no longer has meaning; `Cycle`
also clears it so a mode switch cannot release a burst of owed samples.

### Host demand enters through the existing sink

Extend `SpuAudioSink` with an optional query:

```cpp
using SpuQueuedFn = u32 (*)(void* ctx); // frames pending, 44.1 kHz

struct SpuAudioSink {
    SpuAudioFn push = nullptr;
    SpuQueuedFn queued = nullptr;
    void* ctx = nullptr;
};
```

`frontend_audio_open` fills `push` and `queued`; `frontend_audio_close` clears
both. Headless runners leave `queued` null. The core never sees SDL, and the
sink still discards frames when `push` is null.

Alternative: a blocking pull callback that mixes on demand. It would move SPU
stepping into the SDL call path, couple the core to the frontend's timing, and
make headless capture awkward. A query plus a batch advance keeps the core in
control and stays single-threaded.

### The loop tops up before the field, from a three-field target

The windowed loop gains one call at the top of each iteration, before the field
runs:

```text
while (frontend_pump(frontend)) {
    machine_audio_sync(machine, frontend_audio_wanted(frontend));
    frame_start = frontend_now_ns();
    run fields until frame_ready;
    present;
    pace(frame_start + field_duration);
}
```

`frontend_audio_wanted` reads `SDL_GetAudioStreamQueued`, converts bytes to
44.1 kHz input frames, trims a queue above the maximum, and returns
`max(target - queued, 0)`.

Sizing:

| Constant | Frames | Duration | Why |
| --- | --- | --- | --- |
| target | 2205 | 50 ms | Must exceed one slow field. A 2.4x-slow field (0.41x overall) is ~40 ms; 50 ms leaves margin. |
| maximum | 4410 | 100 ms | Latency and trim ceiling for a stalled device. |
| prefill | 2205 | 50 ms | Starts the device at the target. |

The target is a *cushion*, not a generation amount. In steady state the queue
drains by one field while the field runs, and the next top-up replaces exactly
that much. The deficit formula is therefore self-correcting: a slow field
consumes more, the next query sees a larger deficit, and the SPU produces more.

Alternative: generate at the end of the field. Equivalent arithmetic, but it
leaves the refill until after presentation, which is the jitter-prone part of
the loop. Generating after the pace sleep, at the top of the next iteration,
gives the widest cushion at the moment the next field starts.

Alternative: keep the 23 ms target and generate exactly one field per field.
That cannot cover a field longer than the target, which is the failing case.

### Queue depth is measured in 44.1 kHz input frames

The stream is opened at 44.1 kHz stereo input. If the device runs at 48 kHz, SDL
resamples and `SDL_GetAudioStreamQueued` reports input bytes; dividing by four
gives input frames, whose duration is always `frames / 44100`. The target is
therefore a time, not a device-frame count, and no resampler appears in the
core.

### Headless and `--no-audio` keep the cycle clock

The mode is set once, after `frontend_create`, from whether a queue query was
installed. `--headless`, `--no-audio`, and every runner keep `Cycle`, so
`psx2_test_spu` captures are unchanged. `--precise` uses the same mode as the
normal windowed path so the comparison stays meaningful.

### Accounting lives in the frontend

`Frontend` gains a small stats block with no allocation:

```cpp
struct AudioStats {
    u32 min_queued;
    u32 max_queued;
    u64 frames;
    u32 empty_pushes;
    u32 trims;
    u32 trimmed_frames;
};
```

`frontend_audio_push` records the queue depth before each push, increments
`empty_pushes` when it is zero, and counts trim slices. `--audio-stats` prints
the block on close. The counters cost a few loads and stores on the push path,
which runs about 170 times per second in host mode.

Alternative: always print on exit. Rejected because it pollutes normal runs and
the existing test harnesses parse output.

## Data Layout and Lifetime

- `Machine::spu_clock` is a plain enum field, owned by the persistent arena's
  machine, set once per session.
- `SpuAudioSink::queued` and the frontend's stats block are plain fields on
  structures the frontend and `HostInput` already own; `Frontend` lives in the
  persistent arena.
- `spu_advance_frames` uses the existing 256-frame stage and the existing sink;
  no new buffers, allocation, exceptions, or RTTI.
- The synthetic host clock used by the headless audio runner is a stack
  consumer with a fixed frame budget, not a thread.

## Timing and Accuracy

- In host mode, SPU time follows host audio time. A register write is heard
  within one field plus the queue target, not at an exact sample. The project
  already accepts block-granular observation for interrupts and frames; this is
  the same trade at audio granularity.
- SPU IRQ9, reverb, and capture are unimplemented, so no interrupt behavior
  depends on the sample boundary. SPU transfer and status registers are
  register-driven and unaffected.
- ADSR, pitch counters, ENDX, and voice state advance by exactly the frames
  requested, so sample content for a given number of frames is unchanged.
- The 44.1 kHz rate and the `300h`-cycle sample period remain the defining
  constants for cycle mode (`ps1_docs/spu/soundprocessingunitspu.md`).

## Risks / Trade-offs

- **Audio latency rises to roughly 50-75 ms** (target plus device buffer). →
  Document the bound; keep the target at three fields rather than growing it
  further. A larger target only buys tolerance for slower fields.
- **A blocked main thread still stops production.** → The three-field buffer
  covers ~50 ms of it; longer drags still mute. Accepted and documented.
- **The SPU now runs at a fixed 44.1 kHz even when emulation is slower.** → If
  the mixer cannot sustain that, audio still drops, and total throughput may
  fall slightly on mixer-heavy workloads. Measure the mixer's share with the
  existing profile before and after; the target workload of the change is host
  starvation, not mixer speed.
- **Field time can exceed the target** (below ~0.33x overall). → The queue
  underruns; the next fields repay it once the field rate recovers. No fixed
  buffer can cover an unbounded field.
- **SDL may report a partially consumed stream while resampling.** → Measure
  input bytes and floor to whole frames; the target tolerates one field of
  measurement error.
- **Mode selection errors would silently disable scheduling.** → The setter
  logs nothing but `machine_audio_sync` asserts the mode, and the headless
  suites pin the cycle-clock behavior.

## Observed Behavior

Measured on the completed implementation (Windows, WASAPI, 44.1 kHz):

- Cycle mode: the three SPU captures are byte-identical to the pre-change
  baseline (SHA-256 checked).
- `psx2_test_spu --host-clock`: all three tests pass, with 44,102 / 220,502 /
  176,402 frames captured against targets of 44,100 / 220,500 / 176,400.
- Windowed PlaySong at ~0.98x delivered 838,341 frames in 19 s with depth
  441..2205, zero trims, and no empty-queue pushes; a later run under build load
  delivered 388,521 frames in 8.8 s with three empty-queue pushes. The
  difference tracks how often the test session descheduled the process for
  longer than the 50 ms cushion; it is not a steady-state deficit.
- Headless Stereo with the host clock ran at 0.31x against 0.33x for the cycle
  clock, so the clock change did not add a measurable SPU cost. It stays below
  real time, which is a workload problem rather than a buffering one.

## Migration Plan

1. Add the sink query, the machine clock mode, and the advance helper with the
   cycle mode still selected by default.
2. Switch windowed runs to the host clock after the frontend opens the device.
3. Raise prefill and target, add stats, and add `--audio-stats`.
4. Verify captures are byte-identical in cycle mode, then run the live checks.
5. Rollback is a single commit: windowed runs fall back to the cycle clock and
   the old prefill.

## Open Questions

None that change the approach. The exact SDL device buffer size is
backend-dependent and only affects how much of the target is consumed at open;
the three-field prefill leaves margin either way.
