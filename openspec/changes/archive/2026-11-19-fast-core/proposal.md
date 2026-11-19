# Proposal

## Why

psx2 does not run at real time on the development machine, and the audio
crackles because of it. Measured on the current build:

- Throughput is **5.2 million emulated instructions per second**. A Release
  build of the same source with `CMAKE_CXX_FLAGS_RELEASE=/O2 /Ob2 /DNDEBUG`
  reaches **15.7 MIPS**.
- Real time needs **~34 MIPS** on this CPU (33,868,800 cycles/s, one cycle per
  instruction in the measured loop).
- Five seconds of emulated audio (`PlaySong`) takes **33.8 s** of wall time
  today and **11.9 s** optimized.

Two independent causes:

1. The configured build tree (`out/build/x64-windows`) has every
   `CMAKE_*_FLAGS*` variable empty, so the emulator compiles at the MSVC default
   `/Od` and `NDEBUG` is never defined. A fresh configure produces the correct
   flags, so the cache is polluted and each reconfigure preserves it.
2. Even optimized, the core is roughly half real time. `machine_step` fans out
   to eleven device steps on **every** instruction (`timers_step` ticks three
   timers per instruction), and the CPU decodes through a 64-entry
   function-pointer table so no opcode body can be inlined.

The SPU is not the cause: at seven active voices it does about 300k voice ticks
per second, a couple of percent of a core. The crackle is the host audio stream
starving because emulated time advances slower than wall time.

## What Changes

- **Build configuration**: give Release `/O2 /Ob2 /DNDEBUG` explicitly in the
  preset, add link-time optimization (`/GL` + `/LTCG`), and document how to
  recover a build tree whose cache has lost its flags. The preset, not the
  cache, becomes the source of truth.
- **Batched device advance**: `machine_step` accumulates cycles and advances the
  GPU, timers, SIO0, CD-ROM, DMA, and SPU once per short cycle batch instead of
  once per instruction. Instruction accounting stays per instruction, and every
  device still receives the exact total cycle count.
- **CPU dispatch**: replace the opcode function-pointer table with a switch (or
  a switch fast path for ALU, load/store, and branch opcodes) so the optimizer
  can inline the hot handlers, and trim per-instruction bookkeeping.
- **Presentation**: convert the display row by row with the colour-depth and
  display-enable decisions hoisted out of the per-pixel path.
- **Host audio**: never reset the whole stream on overflow; drop a bounded slice
  of the oldest audio, prefill more generously, and keep the queue bound tight so
  the small drift between the emulated field rate and the display refresh is
  absorbed instead of accumulating.
- **Measurement**: `psx2_test_spu` reports emulated seconds per wall second so
  the acceptance numbers below are reproducible from the CLI.

Acceptance for the change, measured with the existing ROMs:

- At least **30 MIPS** on the budget-differential measurement.
- `PlaySong` (5.0 s emulated) finishes in **6.5 s or less** of wall time.
- Audio captures stay byte-identical to today's output; no functional
  regression in any existing suite.

## Capabilities

### New Capabilities

- `platform/build-config`: the Release build contract — optimization level, `NDEBUG`,
  link-time optimization, and the throughput floor the build must reach, so a
  stale or hand-edited cache cannot silently ship an unoptimized emulator.
- `platform/host-audio`: the host audio contract — bounded latency, in-order
  delivery, slice drops instead of whole-queue resets, and startup prefill.

### Modified Capabilities

- `emulator/machine`: the per-step requirement changes from "every device
  advances on every step" to "devices advance by the cycles accumulated since
  their last update", with the batch granularity stated.

## Impact

Affected code:

- `CMakePresets.json`, `src/v2/CMakeLists.txt`: Release flags, LTO, and a
  documented cache-recovery step.
- `src/v2/machine.{h,cpp}`: cycle accumulator and batched device advance.
- `src/v2/cpu.{h,cpp}`: switch-based dispatch and lighter per-instruction
  bookkeeping. The GTE and load-delay semantics are unchanged.
- `src/v2/frontend_sdl.{h,cpp}`: slice-based queue trimming and prefill.
- `src/v2/main.cpp`: no behavioural change expected; touched only if the audio
  sink wiring needs it.
- `src/v2/spu_test_runner.cpp`: throughput reporting.

Test impact: the CPU, GPU, SPU, and CD-ROM suites must all still pass. Device
timing granularity changes by a few dozen cycles, so the JaCzekanski
`memory-transfer` timing assertions and the amidog CPU suite are the tests to
watch. `ps1_docs/system/dmachannels.md` and `ps1_docs/gpu/timings.md` remain the
references for the timing that batching must preserve, and
`ps1_docs/cpu/cpuspecifications.md` for the load-delay rules the dispatch change
must not disturb.

**Out of scope**: a JIT or block compiler, multithreaded emulation of devices,
hardware-accelerated GPU rendering, cycle-accurate device timing, and the
previously deferred SPU work (reverb, IRQ9, CD audio).
