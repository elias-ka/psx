# Proposal

## Why

The BIOS shell still stops at the SCE logo and never reaches the disc loader, so
the CD-ROM drive added by `add-cdrom` cannot be used by a retail game. The
archived SCE-logo investigation traced the splash and found that every
instruction advances the machine by a fixed `MACHINE_CPU_CYCLES_PER_STEP = 3`.
That ratio produces a `VSync: timeout` and leaves the shell in state 25; a
temporary 1-cycle experiment made the splash fail earlier. The investigation's
fix direction is per-instruction cycle accounting.

The CD-ROM device and its tests are already in place. What is missing is the
machine time that lets the BIOS boot path run at a realistic pace and reach the
disc loader.

## What Changes

- `cpu_step` reports the cycles an instruction consumed; `machine_step` advances
  the GPU, timers, SIO0, CD-ROM, and DMA by that amount instead of a fixed 3.
- Add the documented data-access costs: scratchpad 1 cycle, on-die I/O 5, main
  RAM 7, and BIOS ROM 27 (or 33 with the CD-ROM timing configuration), with the
  load-cost and instruction-fetch simplifications recorded in the design.
- Add multiply/divide latency (6/9/13 cycles for `mult`/`multu`, 36 for
  `div`/`divu`) and stall a HI/LO read until the operation is ready.
- Add GTE command latencies so coprocessor work advances machine time.
- Keep the existing device APIs that already accept a cycle count; only the
  source of that count changes.
- Verify the boot path end to end: `psx2 <bios> --cd <retail>.cue` reaches the
  BIOS disc loader, issues the CD init/TOC/read commands, and starts the game's
  own executable. `--exe` remains a test shortcut and must keep working.
- Add fixed-behavior `psx2_test` checks for the cycle costs and a step-time
  change, plus the existing CPU/GPU/PeterLemon/Jaczekanski regressions.

Explicitly out of scope:

- SCE logo visual composition (the 240/480 layout, palette phase, and display
  snapshot) - a separate presentation change.
- Exact i-cache fill/refill timing, DRAM refresh stalls, write-queue stalls,
  COP0/COP2 register-write delays, and the measured load-shadow overlap. These
  are documented simplifications, not hidden omissions.
- SPU, MDEC, game-specific workarounds, and any further CD-ROM command/IRQ
  work.
- Emulator-side boot hacks: no `_96_init` call, no loader emulation, no
  game-specific patches. The real BIOS runs its own loader.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/cpu`: adds instruction and data-access timing requirements.
- `emulator/machine`: adds the requirement that a machine step advances time by
  the cycles the CPU step consumed.

## Impact

- Code: `src/v2/cpu.h`, `src/v2/cpu.cpp`, `src/v2/bus.h`, `src/v2/bus.cpp`,
  `src/v2/machine.h`, `src/v2/machine.cpp`, `src/v2/gte.h`, `src/v2/gte.cpp`,
  `src/v2/dma.cpp`, and `src/v2/test_base.cpp`.
- Timing: CPU/GPU/SIO0/CD-ROM/DMA advancement changes for every program, so all
  manifests and the boot path need revalidation.
- No CLI, disc format, save, or protocol changes.

Reference material:

- `ps1_docs/cpu/cpuspecifications.md` (load/store costs, load shadow,
  multiply/divide latency, GTE and COP2 delays)
- `ps1_docs/system/memorymap.md` (i-cache regions, scratchpad, access modes)
- `ps1_docs/system/interrupts.md` and `ps1_docs/gpu/timings.md` (VBlank and
  field timing)
- `openspec/changes/archive/2026-11-16-investigate-bios-sce-logo/design.md`
  (the measured splash trace and the cycle-accounting fix direction)
