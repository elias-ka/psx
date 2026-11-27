# Design

## Context

See `proposal.md` - Why. The current execution path has three layers:

- `cpu_step` fetches, decodes, and executes one instruction. It is the reference
  path and is used for BIOS, non-RAM fetches, delay-slot entries, debug-attached
  runs, and `--precise`.
- `cpu_run_block` executes a `CachedBlock` of up to 16 decoded `CachedOp`s. It
  removes decode and block-entry overhead but still switches on `BlockOp` and
  maintains `current_pc`, `pending_load`, `written_mask`, `pc`/`next_pc`,
  exception, and `bus->immediate` state per op.
- `cpu_run_until` schedules blocks between device deadlines and observation PCs.

The block builder already encodes the hard boundaries: delay slots, load modes,
watch-PC exclusion, fetch costs, RAM-only eligibility, and the flush contract.
The interpreter is the differential oracle and the rollback path. The core is
arena-based, has no exceptions or RTTI, and prefers plain data and free
functions. Host targets are x86-64 Windows and Linux.

Benchmark context: on the PeterLemon ADDU workload
(`psx_bench --rom roms/tests/PeterLemon-PSX/CPUTest/CPU/ADDU/CPUADDU.exe
--cycles 100000000`), warmed runs on 2026-11-27 measured 71.1-73.9M emulated
cycles/s for the scheduled block path, 19.6-20.0M for precise single-step, and
58.6-59.5M for `--path nocache`. The block cache is therefore 1.21-1.24x over
`cpu_step`; the rest of the ~3.6x over precise comes from scheduling devices on
deadlines instead of every instruction. Burst-first runs were 15-25% slower
(60.1M scheduled, 46.0M nocache), so compare warmed runs. The remaining cost is
the per-op execution model, which is what this change targets.

## Goals / Non-Goals

**Goals:**

- Add a tiered x86-64 JIT backend over the existing `CachedBlock` IR.
- Preserve exact architectural state and cycle counts, verified against the
  block interpreter and `cpu_step`.
- Keep the interpreter as the fallback for cold, ineligible, non-RAM, watch-PC,
  delay-slot, debug, and `--precise` execution.
- Keep `psx_core` free of third-party code-generation headers.
- Produce a reproducible JIT throughput report.

**Non-Goals:**

- The hardware fastmem window and fault handler; that is the separate
  `add-fastmem-window` change.
- GTE, MDEC, SPU, or GPU recompilation.
- ARM64 or any second code-generation backend.
- SMC page protection, dirty-page invalidation, or a change to the guest flush
  contract.
- Removing `cpu_step` or `cpu_run_block`.
- Debugger changes; an attached client already forces `machine_step`.

## Decisions

### D1 - `CachedBlock` is the JIT IR

The JIT translates the block builder's `CachedOp` array; it never re-decodes
MIPS words. This inherits block boundaries, delay-slot placement, load modes,
watch-PC exclusion, RAM-only eligibility, and per-op fetch costs from one
implementation. Alternative rejected: a second MIPS decoder inside the JIT, which
would duplicate the subtle semantics this project has already paid for.

The trade-off is coverage: every op the interpreter can represent must either be
lowered or routed to an existing C handler. That is acceptable because the cold
handlers already exist and are tested.

### D2 - Tiering and the backend boundary

Execution is selected in this order:

```
cpu_run_until
  |-- watch PC, non-RAM, delay-slot entry, debug, --precise -> cpu_step
  |-- block not hot, ineligible, or compile failed          -> cpu_run_block
  `-- hot RAM block with compiled code                      -> JIT entry
```

`CachedBlock` gains:

```c
void* jit_entry; // null until compiled
u16 hot;         // executions before compilation
u8 jit_state;    // none, pending, compiled, rejected
```

The extra fields cost about 16 bytes per block, or 64 KiB across the 4096-block
cache, allocated from the machine's persistent arena. A parallel `JitBlock`
array owned by the JIT holds the writable code alias, size, patch metadata, and
generation, so the block cache does not grow metadata it never reads.

`CodeCache` carries a plain backend table:

```c
struct JitBackend {
    void* ctx;
    void* (*compile)(void* ctx, Bus* bus, CachedBlock* block);
    void (*flush)(void* ctx);
};
```

`psx_core` sees only function pointers. `psx_jit` implements them with asmjit,
and `psx_host` attaches the backend at machine creation. This keeps asmjit
headers, compile flags, and link requirements out of the core and lets the unit
tests build without the JIT.

The hot threshold is four executions. It is a tuning constant, not a spec
requirement; `--jit=always` bypasses it for tests and benchmarks. Alternative
rejected: compile on first execution, which pays code generation for cold
exception and one-shot paths and risks frame hitches during boot.

### D3 - Block ABI and architectural state

The JIT entry follows the platform x86-64 ABI and pins:

- `rbx = Cpu*`
- `rbp = Bus*`
- `r12 = bus->ram` (the fastmem change replaces this with `fastmem_base`)
- `r13 = local cycles_total`
- guest GPRs remain in `Cpu.gpr[]` in memory

Guest registers stay memory-backed in the first JIT. x86 addressing makes
`[rbx + reg*4]` a single operand, and a full allocator would be a second compiler
to debug. A block-local last-write cache is a later optimization, not a
prerequisite.

The first compiled blocks deliberately mirror `cpu_run_block` per op: set
`current_pc`, clear `exception_taken`, derive `in_delay_slot`/`delay_next`, move
`pending_load` to `previous_load`, update `pc`/`next_pc`, clear `written_mask`,
execute, commit or cancel the pending load, zero `r0`, add cycles, and check for
an exception or `bus->immediate`. This is a compiled copy of the interpreter and
may not be faster; its purpose is to prove the ABI, block boundaries, and
differential harness. Later phases remove state that static analysis proves
unnecessary.

State commit rules at block exit:

- A block with no branch ends at `pc + 4 * count`; a block ending in a branch and
  delay slot ends at the taken target or the fallthrough after the slot.
- `pc` and `next_pc` may be kept in host registers (r14/r15) once the mirror
  phase is green; cold paths materialize them before calling C.
- `r0` writes are skipped. Reads of `gpr[0]` require it to stay zero.
- `written_mask` and `previous_load` need only survive to the next instruction;
  a v1 that mirrors the interpreter keeps them exact, and a later static load
  mode removes them for blocks that do not end with a pending load.
- A block with an unresolved pending load at its boundary is ineligible for v1
  and falls back to `cpu_run_block`.

### D4 - Lowering coverage by phase

| Phase | Lowered inline | Routed to C |
| --- | --- | --- |
| 1 | none; every op calls `cpu_execute_cached_op` | all |
| 2 | shifts, ALU, logic, `lui`, `slt`, branches, jumps, `nop` | loads/stores, mul/div, COP0/2, unaligned, faulting ops |
| 3 | phase 2 plus RAM loads/stores with the segment check | slow memory, `LWL`/`LWR`/`SWL`/`SWR`, all COP |
| 4 | same, plus block chaining and inline IRQ/deadline checks | cold blocks return to the scheduler |

Phase 1 needs a non-static entry point in `cpu.cpp`, for example
`cpu_execute_cached_op(Cpu*, Bus*, CachedOp const*)`, plus cold helpers for the
checked load/store, exception raise, interrupt check, multiply/divide, and COP2
paths. These are cold calls and do not need to be fast.

The phase-3 RAM fast path must include a **segment check**. Masking with
`0x1FFFFFFF` alone maps `0x20000000`, `0x40000000`, `0x60000000`, and
`0xC0000000` to physical zero and would read RAM. The valid top-three-bit values
are 0 (KUSEG below 512 MiB), 4 (KSEG0), and 5 (KSEG1); everything else goes to
the slow path. The `add-fastmem-window` change removes this check by mapping the
invalid regions as guards, but the JIT change must be correct without it.

Device stores are the only stores that can set `bus->immediate`. A RAM store
needs no block-exit check; a store that reaches the slow path checks
`bus->immediate` and leaves the block after applying the store.

### D5 - Code memory and lifetimes

The JIT uses asmjit's `Assembler` with `CodeHolder` and `JitAllocator`, not the
`Compiler` emitter and its virtual registers. Code is allocated with dual mapping
so the executable alias (`Span::rx`) and a writable alias (`Span::rw`) are both
available. The JIT change itself does not patch code, but the fastmem change
needs the writable alias, and dual mapping avoids a later ABI change.

Memory comes from the JIT's executable arena, not the guest arena:

- One `JitAllocator` per backend, sized to hold at least 4096 blocks of about
  512 bytes, or roughly 2 MiB, with room for verification stubs.
- Each compiled block records its `Span`, entry address, and generation in the
  parallel `JitBlock` table.
- On a `code_generation` change, `cpu_run_until` calls `jit->flush()` at a block
  boundary, after the current block has returned. The backend retires all spans
  and clears `jit_entry` on the affected blocks. Never free code that may still
  be executing.
- If the arena fills before a generation change, flush and recompile on demand;
  the evicted block returns to `cpu_run_block` until it is hot again.
- A `CachedBlock` rebuilt in place clears its `jit_entry`; the old span is
  orphaned until the next flush.

The JIT does not free individual spans on block eviction. That keeps the
allocator simple and avoids use-after-free if a chained block is still on the
host stack.

Build integration: asmjit is pinned through CPM like SDL, built `ASMJIT_STATIC`
with `ASMJIT_NO_BUILDER`, `ASMJIT_NO_COMPILER`, `ASMJIT_NO_INTROSPECTION`, and
`ASMJIT_NO_FOREIGN`. It is a separate `psx_jit` target; the project does not
apply LTO or the core PCH to it. `PSX_BUILD_JIT=OFF` builds the emulator without
the dependency.

### D6 - Correctness and measurement

Correctness is gated by the existing differential idea, extended to the JIT:

- For a block without device side effects, run the JIT and `cpu_run_block` from
  identical `Cpu` and RAM snapshots and compare registers, COP0, HI/LO, pending
  loads, program counters, and cycles.
- For blocks with device side effects, use two identical machines and compare
  the architectural state and the device-visible effects.
- Run every CPU, GPU, and SPU suite with `--jit=off` and `--jit=on`.
- Keep `cache->paranoid` on the interpreter path; a word-mismatch invalidates the
  block and its compiled code.

The benchmark gains `--path jit` and `--path all`; it reports emulated cycles,
wall seconds, and rates. Timing is reported, not asserted in CI, matching the
existing benchmark contract.

## Post-JIT benchmark

`psx_bench --rom roms/tests/PeterLemon-PSX/CPUTest/CPU/ADDU/CPUADDU.exe --cycles
50000000 --path all` on 2026-11-27, two warmed runs:

| Run | Precise | Scheduled | JIT | Compiles | JIT / scheduled |
| --- | ---: | ---: | ---: | ---: | ---: |
| 1 | 16.3M | 48.4M | 94.1M | 500 | 1.94x |
| 2 | 21.4M | 57.1M | 132.8M | 500 | 2.32x |

The workload is a small block-bound ALU loop and the absolute rates are
sensitive to host frequency. The JIT is consistently faster than the scheduled
block interpreter after chaining; the game profile remains manual because the
repository has no game image. The command is reported, not asserted in CI.

## Risks / Trade-offs

- [Short blocks pay a fixed lookup/call/return cost] -> Add block chaining and
  inline IRQ/deadline checks in phase 4; measure before deciding the block size.
- [Compilation hitches during boot] -> Hot threshold, `--jit=auto`, and a fixed
  code arena; measure with the game profile.
- [Flush-heavy games recompile every frame] -> Strict invalidation in this change;
  the fastmem change adds mapping-generation revalidation by block words.
- [asmjit build and link cost] -> Separate target, no LTO/PCH, pinned static
  build; the core keeps a function-pointer boundary.
- [Windows CFG or W^X restrictions] -> Dual-mapped code memory; the project does
  not enable CFG by default. If a host enforces CFG on indirect calls, fall back
  to `--jit=off`.
- [Translation bugs in exceptions or load delay] -> Phase 1 mirrors the
  interpreter exactly; phase 2/3 only specialize after the differential passes.
- [Host-specific code generation] -> x86-64 only; other hosts use the
  interpreter and report no JIT.
- [Benchmark noise] -> Report ratios with the workload documented; do not gate CI.

## Migration Plan

1. Phase 0: specialize the block runner and record the baseline. No new backend.
2. Phase 1: add the `JitBackend` boundary, `psx_jit` target, scaffold blocks, and
   the differential harness. JIT off by default.
3. Phase 2: inline ALU and control flow; enable `--jit=on` for the CPU suites.
4. Phase 3: inline RAM memory with the segment check; enable for all suites.
5. Phase 4: hot-block tier, block chaining, inline IRQ/deadline checks; decide
   whether `auto` becomes the default.
6. Phase 5 (optional): block-local register cache, only if the profile shows a
   memory-dependency bottleneck.

Rollback is local: `--jit=off`, `PSX_BUILD_JIT=OFF`, or removing the backend
attachment returns the scheduled path to `cpu_run_block`. No guest state or
persistent format changes.

## Open Questions

- The hot threshold and code-arena size are tuning constants; measure on the
  game profile rather than fixing them in the spec.
- Whether `auto` should be the default after phase 4 depends on the measured
  gain and compile-hitch behavior.
- Block chaining may or may not pay for the deadline check on short blocks;
  phase 4 measures it before the default changes.
