# Proposal

## Why

Windowed playback crackles on sounds that capture cleanly to WAV, so the SPU
itself is not the problem. The host queue is. Audio is produced by the emulation
thread in emulated-cycle time and pushed into an SDL stream, while the frame
loop runs exactly one emulated field per presented field. Production therefore
matches consumption on average, and the queue has no way to recover from a
stall: the prefill is the only cushion, any late field spends it, and after that
the queue sits at zero. A slow field, a window drag, or a workload below real
time turns into dropped audio. Nothing currently measures that, so the failure
is silent.

The missing piece is ownership of the audio clock. The device consumes at
44.1 kHz; the emulator produces at whatever rate the frame loop achieves. A host
audio clock closes that loop: the frames generated per field are derived from
what the device actually consumed and from how far the queue is from its target,
so a stall is repaid instead of becoming permanent.

## What Changes

- Add a host audio clock for windowed runs. After each field the frontend
  reports queued frames, and the machine generates the frames needed to bring
  the queue back to a three-field target.
- Keep the cycle-clocked path as the default whenever no host device is
  attached (headless runs, WAV capture, CPU/GPU/SPU runners), so captures stay
  deterministic and unchanged.
- Give the machine an explicit SPU clock mode: `cycles` (existing) or `host`
  (selected when a host sink provides a queue query). In host mode the SPU
  deadline is removed from `machine_run` and `machine_step`, and the SPU is
  advanced in one batch per field by the audio clock.
- Extend `SpuAudioSink` with an optional queue-query callback so the core can
  ask the host how much audio is pending without depending on SDL. A null query
  means no host clock.
- Raise the prefill and target to three fields, keep the slice-trim behaviour and
  roughly the existing maximum, and expose counters (minimum depth, pushes into
  an empty queue, trims, underrun frames) behind a debug flag or an exit
  summary.
- Add a synthetic host clock for the headless SPU runner so the new path is
  exercised without opening a device.

**BREAKING** (machine timing contract): with the host clock active, SPU time is
no longer derived from CPU cycles. SPU register writes take effect within one
field rather than at the exact sample, and the scheduled loop no longer stops on
SPU sample deadlines.

Out of scope: reverb, SPU IRQ9, capture buffers, CDDA mixing, a threaded audio
producer, a real-time resampler or dynamic rate control, changes to the frame
pacer or presentation path, and any change to the frozen v1 emulator.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/spu`: the cycle-clock requirement is qualified to that mode, and a
  host clock that produces frames on request is added. The 44.1 kHz sample
  contract stays the same.
- `emulator/machine`: the SPU advances from host audio demand in windowed runs,
  and the scheduled loop stops only on non-SPU device deadlines in that mode.
- `platform/host-audio`: the queue is actively maintained at a target depth,
  prefill is sized to more than the device buffer, and underruns become
  observable.

## Impact

Affected code:

- `src/v2/spu.h`, `src/v2/spu.cpp`: clock-source state, a frames-based advance
  helper, and the optional sink query.
- `src/v2/machine.h`, `src/v2/machine.cpp`: SPU clock mode, deadline suppression,
  per-field audio advance, and config wiring.
- `src/v2/frontend_sdl.h`, `src/v2/frontend_sdl.cpp`: queued-frame query,
  prefill/target constants, trim accounting, and instrumentation.
- `src/v2/main.cpp`: per-field top-up in the windowed loop; the deterministic
  cycle path stays for `--headless`, `--no-audio`, and the test runners.
- `src/v2/spu_test_runner.cpp`: unchanged capture output, plus an optional
  synthetic host clock for the new path.

Hardware reference: `ps1_docs/spu/soundprocessingunitspu.md` (44.1 kHz output,
`300h` cycles per sample).

No new dependencies. All new state is plain fields on existing machine and
frontend structures; no allocation, exceptions, or RTTI.
