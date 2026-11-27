# Proposal

## Why

The scheduled block interpreter is the largest single cost in a game frame
(~47% of the Symphony of the Night title-screen profile) and still spends about
14 ns per guest instruction on the ALU benchmark. The block cache already
removed decode and per-instruction device fan-out; the remaining cost is the
per-op switch and bookkeeping in `cpu_run_block`. A JIT backend over the same
`CachedBlock` IR removes that cost and creates headroom for higher internal
resolution, lower-end hosts, and faster test runs.

## What Changes

- Add an optional x86-64 JIT backend that translates `CachedBlock` IR into host
  code. `CachedBlock` remains the single IR; the JIT never re-decodes MIPS.
- Tier the execution path: `cpu_step` for non-RAM, watch-PC, delay-slot, and
  debug-attached runs; `cpu_run_block` as the cold/interpreter backend; and the
  JIT for hot RAM blocks. The interpreter stays the reference and rollback path.
- Compile a block after a small hot threshold. Fall back to the interpreter for
  blocks with unrepresentable operations or an unresolved pending load at the
  block boundary.
- Preserve exact architectural state and cycle counts, including delay slots,
  pending loads, exceptions, multiply/divide stalls, and GTE command latency.
- Add a `psx_jit` library behind a plain `JitBackend` function-pointer interface
  so `psx_core` stays free of asmjit headers. Add `PSX_BUILD_JIT` and
  `--jit=off|on|auto`.
- Use asmjit's `Assembler` and `JitAllocator` (dual-mapped code memory) through
  CPM; do not use asmjit's `Compiler` or virtual-register allocator.
- Add a per-block differential mode (JIT vs `cpu_run_block` vs `cpu_step`) and a
  `psx_bench --path jit` throughput report.
- In a later phase, link compiled blocks directly and inline the IRQ and
  deadline checks; a cold block still returns to the scheduler.
- Out of scope: the hardware fastmem window (separate `add-fastmem-window`
  change), GTE/MDEC recompilation, GPU/rasterizer work, SMC page protection,
  ARM64 code generation, and debugger or breakpoint changes. The debugger
  already forces `machine_step`, so the JIT is inactive while a client is
  attached.

## Capabilities

### New Capabilities

- `emulator/jit-execution`: tiered host-code execution of cached blocks,
  compiled-code lifetime, state and cycle equivalence, fallback, and benchmark
  reporting.

### Modified Capabilities

- None. `emulator/block-execution` continues to define the cached-block
  semantics the JIT must preserve; the JIT-specific behavior is new.

## Impact

- Affected code: `src/emulator/cpu.cpp`, `block_cache.*`, `machine.*`,
  `src/tools/benchmark.cpp`, `src/CMakeLists.txt`, `externals/CMakeLists.txt`.
- New target `psx_jit` (`jit.h`, `jit_x64.cpp`), linked by `psx_host` and
  `psx_bench`; `psx_core` exposes a `JitBackend` struct of function pointers.
- New dependency: asmjit (Zlib), pinned through CPM like SDL, built static with
  `ASMJIT_NO_BUILDER`, `ASMJIT_NO_COMPILER`, `ASMJIT_NO_INTROSPECTION`, and
  `ASMJIT_NO_FOREIGN`; no LTO or PCH on the third-party target.
- Hardware reference: `ps1_docs/cpu/cpuspecifications.md` (delay slots, load
  delay, fetch and data costs),
  `ps1_docs/kernelbios/file-execute-and-flush-cache.md` (flush contract).
- Validation: PeterLemon 29/29, JaCzekanski CPU/GTE, block differential, GPU and
  SPU suites, and `psx_bench` JIT-vs-interpreter ratios. Timing is reported, not
  asserted in CI.
