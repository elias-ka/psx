# Proposal

## Why

The v2 foundation is in place, but the emulator spine is not. Before CPU and
device work spreads, the project needs an agreed machine/bus architecture and a
deterministic CPU-only test loop.

The PS1 memory map is not a flat address space: KUSEG/KSEG aliases, configurable
RAM/BIOS mirrors, partial-word MMIO, and the write queue make ad-hoc address
checks expensive to extend and easy to get wrong. Starting CPU bring-up against
external test ROMs gives a concrete definition of done before GPU, SPU, or
CD-ROM work begins.

## What Changes

- Define a hybrid bus: normalize KUSEG/KSEG aliases, apply RAM/BIOS mirror
  configuration, use direct paths for RAM/BIOS/scratchpad, and dispatch other
  addresses to width-aware I/O handlers.
  References: `ps1_docs/system/memorymap.md`,
  `ps1_docs/system/partialwordwrites.md`, `ps1_docs/system/memorycontrol.md`,
  and `ps1_docs/system/iomap.md`.
- Define machine ownership: one persistent machine arena for all emulated state
  and one frame scratch arena reset each frame. Device state is allocated at
  startup; reset and save-state behavior are explicit rather than raw arena
  dumps.
- Build the core as data-oriented plain data and free functions: plain structs
  with public fields, explicit context parameters, arena-owned contiguous
  storage, and data-driven dispatch tables. Do not use inheritance, virtual
  dispatch, pimpl, `std::unique_ptr`, or `std::function`; do not use C++
  exceptions or RTTI.
- Define the R3000A CPU surface needed by the CPU test harness: instruction
  fetch/decode/execute, branch and load delay, memory access widths, COP0
  exceptions, and cache-isolation behavior. Detailed instruction coverage can
  grow incrementally.
  References: `ps1_docs/cpu/cpuspecifications.md` and
  `ps1_docs/system/interrupts.md`.
- Add test ROMs as shallow submodules under `roms/tests`:
  `JaCzekanski-ps1-tests` for the primary CPU/TTY tests and
  `PeterLemon-PSX` for visual tests later. Only CPU tests are wired into this
  phase.
- Define a CPU-only test harness: load PS-EXEs through a BIOS/TTY environment,
  run selected CPU tests, parse TTY output, and report pass/fail.
- No v1 changes.

## Capabilities

### New Capabilities

- `emulator/machine`: owns the persistent machine arena, the frame scratch
  arena, device state ownership, reset lifecycle, and non-overlapping state
  lifetimes.
- `emulator/bus`: decodes physical addresses, handles KUSEG/KSEG aliases and
  configurable mirrors, serves RAM/BIOS/scratchpad, and dispatches width-aware
  I/O with partial-write and write-queue policy.
- `emulator/cpu`: executes R3000A instructions with branch and load delay,
  width-aware memory access, COP0 exceptions, and cache-isolation behavior
  sufficient for CPU test ROMs.
- `testing/cpu-harness`: loads PS-EXE CPU tests, runs them in a BIOS/TTY
  environment, captures TTY output, and reports pass/fail.

### Modified Capabilities

None. The foundation specs (`core/arena`, `core/strings`,
`core/diagnostics`, `platform/memory`) are used as-is.

## Impact

- `src/v2/` gains machine, bus, CPU, and test-harness modules plus tests.
- `roms/tests/` gains shallow submodules for `JaCzekanski/ps1-tests` and
  `PeterLemon/PSX`, with a provenance and license README.
- `psx2` gains a CPU test target that reports TTY pass/fail output.
- The harness requires a user-provided BIOS image; no BIOS is vendored.
- Out of scope for this phase: GPU rendering, SPU, CD-ROM, MDEC, GTE
  arithmetic, visual test comparisons, and any v1 changes.
