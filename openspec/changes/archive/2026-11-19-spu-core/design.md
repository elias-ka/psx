# Design

## Context

See `proposal.md` — Why. The constraints that shape the approach:

- `src/v2` models devices as plain structs owned by `Machine`, mutated by free
  functions (`cdrom_read`, `timers_step`, ...), dispatched from
  `machine_io_read`/`machine_io_write` inside the single `0x1F801000` region,
  and advanced from `machine_step` by the CPU step's cycle count
  (`openspec/specs/emulator/machine/spec.md`).
- All long-lived state comes from the machine's persistent arena; nothing
  allocates after `machine_create`.
- SDL is confined to `frontend_sdl.cpp`. `psx2_base` has no platform-layer
  dependency.
- The SPU window `0x1F801C00..0x1F801FFF` lies inside the already-registered
  `0x1F801000` / `0x1000` region. Today it falls through to the raw `io_regs[]`
  byte array.
- `dma_run_pending` clears channel 4's pending bit without effect.
- Host pacing is field-based: `frontend_pace(frame_start +
  gpu_field_duration_ns())`, with vsync enabled on the renderer.
- The CPU clock is 33,868,800 Hz and the SPU sample rate is 44,100 Hz, so one
  sample is exactly 768 CPU cycles. This is the load-bearing constant of the
  whole design.

## Goals / Non-Goals

**Goals:**

- One device that plays SPU-ADPCM samples in the correct pitch, envelope shape,
  stereo position and pan, with deterministic integer arithmetic so a capture is
  reproducible on every host.
- Audio timing derived from instruction timing, not from a wall clock or a
  per-field bulk mix, so headless ROM tests observe exactly what a windowed run
  hears.
- A core that is SDL-free and a frontend that is the only place an audio device
  exists, mirroring the existing `pad_input` callback pattern.
- A ROM-driven test path that needs no audio hardware.

**Non-Goals (design-level boundaries beyond the proposal):**

- Bit-exact matching of hardware rounding and saturation. The arithmetic is
  fixed and documented, not reverse-engineered.
- Emulating the `DEV4_DELAY`-dependent 32-bit write halfword loss, or the
  documented `SPUSTAT`/`ATTR` settling quirks beyond the one-sample mode lag.
- Reverb, `IRQ9`, capture buffers, and the CD audio input matrix.

## Decisions

### The SPU is its own `Sbus16` bus region

`bus_register(SPU_BASE, SPU_SIZE, ..., RegionKind::Sbus16)` runs before the
shared `0x1F801000` region so `find_region` selects the SPU first. The shared
region is `RegionKind::OnDie`, whose `dispatch_write` collapses every store into
a 32-bit lane-shifted word. That loses the halfword alignment and the 8-bit
write rules the SPU needs. `Sbus16` splits a word into two halfword writes and
passes byte stores through unchanged, which is exactly the documented bus
behaviour.

Alternative rejected: a branch inside `machine_io_write`. The write has already
been lane-shifted to `width == 4` by the time the handler sees it, so the
original access width cannot be recovered.

### Register file mirror plus decoded voice state
`Spu` keeps `u16 regs[0x200]` covering `0x1F801C00..0x1F801FFF` and a parallel
`SpuVoice voice[24]` of decoded fields. Writes update `regs[]` *and* decode into
voice state; reads are served from `regs[]` except `ENDX`, `ENVX`, and `SPUSTAT`,
which are computed.

Rationale: `roms/tests/JaCzekanski-ps1-tests/spu/test/test.exe` writes every bit
of `0x1F801D80` and reads it back at 8, 16, and 32-bit widths, including
reserved bits. A decode-on-read design would have to model that round trip
anyway; a flat halfword mirror gets it for free and keeps "what software wrote"
distinguishable from "what the hardware is doing".

Alternatives rejected: no mirror with per-register switch decode (fails
readback of unused and reserved bits), or storing only decoded fields (cannot
reproduce reserved-bit readback).

### Sample clock as a cycle accumulator inside `machine_step`

```
spu_step(cycles): accum += cycles; while (accum >= 768) { accum -= 768; sample_tick(); }
```

Rationale: the machine spec already requires devices to consume the step's
cycle count, and instruction timing is the only clock that makes register writes
land in the right sample. A per-field bulk mix would let a mid-field `KON` write
affect samples that were produced before it, which is audible on short percussive
samples. A dedicated host timer would desynchronise from emulated time and make
captures nondeterministic.

One sample is generated per 768 cycles; at 59.83 NTSC fields per second that is
~737 frames per field, matching 44,100 Hz without a drift correction of its own.

### Audio delivery: a sink callback, not a core-owned ring buffer

`spu.h` declares `using SpuAudioFn = void (*)(void* ctx, i16 const* frames, u32
frame_count)` and a `SpuAudioSink { SpuAudioFn push; void* ctx; }`. The SPU
mixes into a fixed `i16 stage[256 * 2]` and calls `push` when it fills, and again
at a field boundary. `MachineConfig` carries `SpuAudioSink*` (pointer, not value)
because `machine_create` runs before `frontend_create` in `main.cpp`, matching how
`HostInput` supplies pad input later. `main.cpp` owns the sink struct for the
program's lifetime; `frontend_create` fills it in and `frontend_destroy` clears
it.

Rationale: `SDL_AudioStream` is internally thread-safe, so the emulation thread
may push while SDL's audio thread pulls. The core therefore needs no atomics, no
SPSC ring, and no knowledge of threads. The flush size (256 frames ≈ 5.8 ms)
bounds added latency while keeping the call rate low.

Alternatives rejected: a core-owned lock-free ring read by SDL (adds atomics to
`psx2_base` and a second source of truth for "how much audio exists"); an
`SDL_AudioStream` get-callback that generates frames on the audio thread (the
audio thread would read and mutate CPU, bus, and device state concurrently with
`machine_step`).

### Native 44100 Hz S16 stereo; SDL converts to the device rate

The stream is opened as 44100 Hz, `SDL_AUDIO_S16`, 2 channels, and SDL's
resampler converts to whatever the device runs at. Rationale: one sample rate
inside the emulator, capture tests are exactly 44,100 frames per emulated second,
and no resampler has to be written or validated. A device-rate mixer would put a
variable-rate resampler in the core and make captures depend on the host device.

### Frame-mastered pacing with a bounded audio queue

The existing field deadline stays authoritative. Each field produces ~737
frames; the sink drops the oldest queued samples if `SDL_GetAudioStreamQueued`
exceeds roughly four field periods, and the device is pre-filled with three
blocks of silence before `SDL_ResumeAudioStreamDevice`.

Rationale: the host audio crystal and the frame deadline drift by tens of ppm,
which is inaudible over a session but unbounded over an hour. A cap converts
drift into an occasional dropped block instead of steadily growing latency or a
permanent underrun. Audio-master pacing (running fields when the queue runs low)
would restructure the main loop and interact with vsync; `SDL_SetAudioStreamFrequencyRatio`
remains available as a later, localised fix if a title needs tighter sync.

### Per-voice decoded block cache

Each voice stores `u16 decoded[28]` plus `u8 block[16]` and a 4-entry
`i16 history[4]`. A block is decoded once when the pitch counter crosses into it.

Rationale: the adaptive filter is stateful across the 28 samples, so on-demand
per-sample decoding would repeat the filter recursion 28 times per block; caching
is both simpler and cheaper. Cost is ~112 bytes per voice, ~2.7 KiB total.

### Envelope evaluation with per-phase precomputation

`adsr_step` follows the pseudo-code in
`ps1_docs/spu/soundprocessingunitspu.md` (*Envelope Operation depending on
Shift/Step/Mode/Direction*), computing `AdsrStep` and `CounterIncrement` when a
phase begins and stepping once per 44.1 kHz tick.

Shift values above 26 are clamped to 26. The document states that higher values
behave inconsistently on hardware and depend on other bits; clamping keeps the
envelope monotonic and avoids a hang on a zero-increment counter.

### Shared noise generator clocked at the documented average rate

One 16-bit LFSR for all voices: `Parity = bit15 ^ bit12 ^ bit11 ^ bit10 ^ 1`,
then shift left and feed the parity into bit 0. Noise voices output
`(NoiseLevel * ENVX) >> 15`.

The clock uses the average rate the document states for a given shift and step,
`(4 + NoiseStep) / (20000h >> NoiseShift)` clocks per sample, instead of the
exact eighth-of-period positions. The rate is what makes noise sound different
when a game changes `SPUCNT`; the sub-period phase is inaudible and would add
state for no observable gain.

### Mixing order and saturation

Per voice: `level = (sample * env) >> 15`, then `L = (level * vol_left) >> 15`
and `R = (level * vol_right) >> 15`. Voices accumulate in `i32`. After
summation, `(sum * mvol) >> 15` per channel, then clamp to `-32768..32767` and
store `i16`. Output is forced to zero while `SPUCNT` bit 15 (enable) or bit 14
(unmute) is clear.

Both voice volumes and the main volume use the register's 15-bit `volume/2`
encoding, so `3FFFh` is full scale. Applying the raw halfword instead would make
every game run at half volume; that was visible as a 6 dB drop in the capture
RMS during implementation.

The exact hardware ordering of envelope and volume products is not fully
documented; this ordering keeps every intermediate in range, is stable across
hosts, and only affects level, not structure.

### `KON`/`KOF` serviced at the next sample tick

Writes set pending bits; `sample_tick` applies them, clears `ENDX` on key on,
resets the envelope to zero, and starts attack. The documented 2-sample service
grid and 4 silent samples are not modelled.

Rationale: the grid phase differs per power-on and is explicitly described as
unobservable in any stable way; the four silent samples only shift the attack by
90 µs. `ENDX` semantics, which games actually poll when freeing voices, are kept.

### DMA channel 4 reuses the existing completion path

Add `DMA_CHANNEL_SPU = 4` and `dma_run_spu`, mirroring `dma_run_cdrom`: compute
the word count from burst or request mode, read or write the SPU data port,
advance `MADR` by 4, then `dma_finish_channel`. The transfer only has an effect
when the SPU's applied transfer mode matches the direction (DMA write for
RAM-to-device, DMA read for device-to-RAM); otherwise it completes without
moving data, so a game that mis-sequences `SPUCNT` does not hang.

Rationale: `memory-transfer/memory-transfer.exe` sequences `SPUCNT`, polls
`SPUSTAT`, then starts DMA4 and expects the data to land. Reusing
`dma_finish_channel` keeps the `DICR`/IRQ3 rules in one place.

### Eight-bit writes duplicate the byte

Odd-address byte writes are ignored; even-address byte writes are applied as a
halfword write of the byte duplicated into both halves.

The document's example (`li v0,12345678h; sb v0,port` writes `5678h`) implies the
whole source register is visible on the 16-bit bus. The CPU/bus interface in v2
passes only the stored byte, so the upper half cannot be recovered. Duplicating
the byte is the closest in-range behaviour, keeps the write effective, and is
recorded as an intentional deviation. Reads are unaffected.

### Test harness mirrors the GPU harness

New `psx2_test_spu` target and `roms/tests/spu_audio_tests.txt`. The register and
memory ROMs are TTY tests and run through the existing `psx2_test_cpu` harness
with `roms/tests/spu_tests.txt`. The audio ROMs print nothing and loop forever,
so `psx2_test_spu` boots the BIOS, sideloads the EXE, resets the capture at the
handoff, and records a fixed number of frames instead of waiting for a marker.
That is why the audio manifest is `name | exe | frames | check` rather than the
TTY manifest's `name | exe | log | marker`.

Assertions are structural: frames produced, RMS above a floor, clipped fraction
below 1%, and, for `stereo`, left-dominant then right-dominant quarters.
`--dump-wav <dir>` writes 44.1 kHz S16 WAV files for listening. No golden-sample
equality test: it would lock in our own rounding rather than hardware's.

### DMA completion is deferred by the transfer duration

`dma_run_spu` moves its data eagerly but keeps `D4_CHCR`'s start bit set for
`words * 16` cycles, then calls the existing `dma_finish_channel`. Request-mode
transfers must let code run between blocks: `memory-transfer.exe` asserts that
the completion poll did not succeed on its first iteration and that the measured
duration lands between 0.1× and 1.1× of 16 cycles per word. Completing inside the
starting instruction fails both checks.

## Risks / Trade-offs

- [Register writes take effect immediately, while hardware applies them at the
  44.1 kHz boundary] → transfer-mode changes are the only ones software polls,
  and the mode bits are applied to `SPUSTAT` on write. That is inside the
  documented one-sample window, and it is deliberately earlier than the doc
  suggests: applying them at the next tick makes the 100-iteration poll loops in
  `memory-transfer.exe` timing-dependent.
- [Voice state is locked to a 4-sample interpolation window across block
  boundaries] → the history ring buffer is shifted on every decoded sample, so a
  block boundary is not a special case; a boundary bug would show as a click in
  `PlaySong`, which is the listening test.
- [Skipping released voices deviates from hardware, which keeps reading RAM] →
  inaudible and unobservable without `IRQ9`; revisit when `IRQ9` lands.
- [Integer mixing order is not hardware-exact] → capture assertions are
  tolerance-based; if a title needs exact levels, the ordering is a one-function
  change in `spu.cpp`.
- [512 KiB of sample RAM is always allocated] → 8 KiB of 64 MiB arena budget; not
  worth paging or sharing.
- [Dropping queued audio on overflow] → at most one block (~6 ms) is lost per
  occurrence, far less intrusive than letting latency grow without bound.
- [CD audio is not mixed] → titles that rely entirely on CD-DA or XA-ADPCM for
  music will still be silent even though SPU voices work; that is why the CD path
  is the next change, not a subset of this one.

## Migration Plan

No migration: the device is new and nothing else changes shape. `--no-audio`
provides a rollout escape hatch, and the sink being optional means headless and
test paths never open an audio device. Reverting means deleting `spu.{h,cpp}`,
the channel-4 branch, and the frontend audio calls.

## Open Questions

- Whether `0x1F801DAC` (RAM size control) needs behavioural modelling beyond
  store-and-readback. `memory-transfer` writes `0x0004`; no test exercises another
  value. Safe to revisit if a ROM fails on it.
- Whether `VOLXL`/`VOLXR` at `0x1F801E00` must mirror the sweeping volume for any
  real title. They can be served from the register file for now.
