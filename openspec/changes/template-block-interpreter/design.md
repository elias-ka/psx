# Design

## Context

See `proposal.md` for motivation. The current scheduled path runs
`cpu_run_block`, which calls `step_cached_op` per cached op; that function
performs the per-op architectural bookkeeping and calls `cpu_jit_execute_cached`,
a large switch over `BlockOp`. Loads and stores enter `load_mem`/`store_mem`
with runtime `width` and `sign` arguments and dispatch again through a switch.
`src/emulator/bus.cpp` already uses a small `template <u32 Width>` family for
the bus, so the pattern is established; this change applies the same idea to
the interpreter's memory class and removes the per-op state round-trip.

The archived `2026-12-01-turbo-cpu-core` design records the deferred D7 shape:
a local-state runner plus six load and three store instantiations. This change
is that deferred work, narrowed to the interpreter.

Hardware behavior stays with `ps1_docs/cpu/cpuspecifications.md` (fetch/data
costs, load delay, branch delay slot, exceptions) and the existing
`emulator/block-execution` requirements.

## Goals / Non-Goals

**Goals:**

- Resolve the load width/sign class and store width at compile time for the
  interpreter hot path.
- Remove per-op `Cpu` field round-trips for common ALU, shift, logic, immediate,
  branch, and jump ops.
- Keep the specialization set small, explicit, and reviewable.
- Preserve exact single-step semantics, including pending loads, delay slots,
  exceptions, and cycle accounting.
- Produce a paired interpreter gain of at least 1.10x and stay inside the 10
  percent clean-rebuild budget.

**Non-Goals:**

- No new JIT backend, register cache, fastmem, or trace work.
- No per-opcode template family, no computed-goto interpreter, no function
  pointer per op.
- No `CachedOp` or `CachedBlock` layout change unless measurement shows a
  concrete need.
- No device-timing, block-boundary, or observation-PC policy change.
- No absolute throughput claim beyond the existing 75M floor.

## Decisions

### D1 - Fixed width/sign memory templates

Replace the runtime width/sign switch in the interpreter path with:

```c
template <u32 Width, bool Sign>
static bool load_bus(Cpu* cpu, Bus* bus, u32 addr, u32* out);

template <u32 Width>
static bool store_bus(Cpu* cpu, Bus* bus, u32 addr, u32 value);
```

They keep the existing return contract: `false` means the access raised an
exception, and `true` means `out` or the store completed.

The instantiation set is exactly `Width` in `{1, 2, 4}` and `Sign` in
`{false, true}` for loads, plus the three store widths. Sign extension uses
`if constexpr`; the address-alignment check uses `if constexpr (Width > 1)`.
Out-of-range widths become a compile error, not a runtime `default` case.

The op switch already knows the concrete `BlockOp` (`Lb`, `Lbu`, `Lh`, `Lhu`,
`Lw`, `Sb`, `Sh`, `Sw`), so it selects the instantiation directly without new
metadata or an indirect call. `load_mem`/`store_mem` keep a thin runtime
dispatcher for the JIT helper entry points (`cpu_jit_load`, `cpu_jit_store`) and
for cold callers; the dispatcher switches once per helper call, not per block
op.

Alternative rejected: a table of function pointers per width/sign. It replaces
a predictable switch with an indirect call on every access and prevents
inlining. Alternative rejected: `template <BlockOp>` handlers. That multiplies
instantiations across the whole opcode set for no additional specialization.

### D2 - Local-state block runner

`cpu_run_block` becomes the specialized runner. It keeps the hot architectural
fields in a stack-local `BlockState`:

```c
struct BlockState {
    u32 pc;
    u32 next_pc;
    u32 current_pc;
    u64 cycles_total;
    PendingLoad pending_load;
    PendingLoad previous_load;
    u32 written_mask;
    bool delay_next;
    bool exception_taken;
};
```

The general register file stays in `Cpu::gpr`; copying all 32 registers per
block costs more than it saves. Common ops read and write `cpu->gpr` directly
but use `BlockState` for PC, cycle, pending-load, and written-mask updates. The
runner writes the state back to `Cpu` at block end and before any call that can
observe it.

Sync points, where the runner flushes `BlockState` to `Cpu`, calls the existing
handler, and reloads what the handler may have changed:

- complex ops: COP0, COP1, COP2/COP3, multiply/divide, GTE moves and commands,
  unaligned `LWL`/`LWR`/`SWL`/`SWR`, and cache-flush stores;
- any op that can take an exception, including `SYSCALL`, `BREAK`, overflow,
  address errors, and coprocessor-unusable faults;
- device or I/O loads/stores and the JIT slow path;
- block end.

Common ALU, shift, logic, immediate, branch, and jump handlers are small inline
functions over `BlockState` and `Cpu::gpr`. They preserve `written_mask`,
`previous_load`, and `pending_load` exactly as `step_cached_op` does today.
`cpu_jit_step_op` remains the single-op entry used by the JIT and tests and
routes to the same handlers.

The runner, its local handler switch, and the state sync/finish helpers are
force-inlined. Without that, MSVC kept `BlockState` in memory across the helper
calls and the scheduled ALU rate fell from about 74M to 36M cycles/s. With
force-inlining the same code reached about 88M, so inlining is a hard
implementation constraint, not a tuning preference. The force-inline macro is
local to `cpu.cpp` and does not affect any other translation unit.

The local non-memory ops cannot fault or queue a load, so their finish path
skips the pending-load and exception tests and only performs the deferred
commit of the previous load. The runner is also instantiated twice, for blocks
with and without side exits; the common no-side-exit block drops the per-op
`BLOCK_OP_SIDE_EXIT` test. Both are bounded compile-time variants, not
per-opcode templates.

Localizing the aligned loads and stores was evaluated and rejected. An
out-of-line memory handler takes `BlockState*`, so MSVC must spill the state
around every memory call; fully inlining the memory handlers instead bloats the
loop and spills registers. Both versions measured about 41M cycles/s, roughly
half the 88M of the ALU-local runner. The memory path therefore keeps the
compile-time width/sign templates but returns to the synchronized handler
switch at each memory op.

Alternative rejected: caching the whole `Cpu` in locals and copying it back at
block end. The register file and device-visible fields are too large, and any
helper would need a full copy. Alternative rejected: a function-pointer threaded
interpreter. MSVC has no computed-goto labels, the dense `BlockOp` enum already
lowers to a jump table, and indirect calls cost more than the bookkeeping this
change removes.

### D3 - Keep the dense opcode switch

The interpreter keeps one `switch` over the dense `BlockOp` id. The compiler
already lowers it to a jump table. The builder may use a `consteval` table for
cold op classification (hot/cold, width/sign class, sync requirement), but that
table is built at compile time in `block_cache.cpp` and does not create
per-opcode template instantiations.

Alternative rejected: a generated handler table with `constexpr` registration.
It obscures the opcode mapping and adds build-time machinery for a dispatch
that is already table-driven.

### D4 - One semantic path, no feature flag

Every scheduled block-interpreter run uses the specialized path. `--jit off`
still runs it; compiled blocks that fall back to the interpreter also use it.
The one-instruction path remains the reference implementation and is never
removed or unified with the block runner. This avoids a second performance mode
that tests would not cover.

### D5 - Measurement and build budget

Interpreter throughput on this host moves with host frequency and background
load: earlier sessions measured scheduled ALU runs between roughly 42M and 61M
cycles/s, while the baseline session for this change measured 71.1M-77.2M. An
absolute floor would mostly measure host state. The acceptance measurement
therefore builds the pre-change and post-change binaries, alternates them at
least five times on the documented ALU workload (`psx_bench --path all
--cycles 20000000`), and compares medians. The design records absolute rates and
min/max spread as well. The existing 75M absolute floor stays in the spec; it is
not raised on the strength of one noisy run.

Baseline session (2026-12-01, Release, five counted runs plus a sixth sanity
run). The median is over the first five; min/max cover all six:

| Tier | Median | Min | Max |
| --- | ---: | ---: | ---: |
| Precise | 20,235,549 cycles/s | 19,522,680 | 20,492,452 |
| Scheduled block | 74,057,067 cycles/s | 71,092,847 | 77,228,514 |
| JIT | 393,626,641 cycles/s | 365,991,111 | 404,640,613 |

The sixth run landed inside the six-run range for every tier. The preserved
baseline binary is `psx_bench_baseline.exe` with SHA-256
`c2211f81bad9b899ad7dc1a22e213551646f665009fd3731db796553d27314ab`.

Compile time is measured with three clean Release builds of the core before and
after, using the documented build command. Baseline results were 21,692 ms,
20,257 ms, and 20,230 ms; the median is 20,257 ms. The 10 percent budget is a
median comparison, not a single build.

### D6 - Correctness surface

The existing block-versus-single-step differential tests remain the primary
gate. Add cases that sweep every cached `BlockOp` through the specialized path,
compare the full `Cpu` snapshot after each op, and include: load-delay read and
write, `LWL`/`LWR` merge after a pending load, `r0` writes, a branch delay slot,
a taken branch, a device store that ends the block, and exceptions from load,
store, syscall, break, overflow, and coprocessor-unusable paths. The GPU
golden-image suite and the PeterLemon CPU manifest remain required.

## Measured results

Acceptance session on the reference machine, Release build, baseline and
candidate binaries alternated with `tools/bench_interpreter_pairs.py`.

Paired ALU measurement, 21 counted pairs plus two warmup pairs:

| Binary | Median | Min | Max |
| --- | ---: | ---: | ---: |
| Pre-change baseline | 79,278,303 cycles/s | 68,221,781 | 81,646,688 |
| Specialized interpreter | 89,558,599 cycles/s | 78,585,101 | 94,129,991 |

The median ratio is **1.130x**, above the 1.12x floor, and both the candidate
median and its minimum stay above the 75M cycles/s absolute floor. The
side-exit runner variant and the non-memory finish simplification account for
the improvement from the first 1.106x measurement to 1.130x.

The 3,000-field game workload (`--path game --press
start@3600,cross@3720,cross@7600 --stats`) ran at 473.5 fields/s with about
595M execution-core cycles/s, against 468.6 fields/s and about 600M cycles/s
for the baseline binary. The block tier is only about 0.2-0.3% of the frame, so
the interpreter gain is inside game-host noise; JIT and precise-core throughput
did not regress.

Clean `psx` target builds measured 18,054 ms, 18,226 ms, and 17,320 ms after the
change (median 18,054 ms), against 21,692 ms, 20,257 ms, and 20,230 ms before
(median 20,257 ms). The candidate median is 0.89x the baseline median, inside
the 1.10x build budget.

The instantiation set is exactly `load_bus<1,true>`, `load_bus<1,false>`,
`load_bus<2,true>`, `load_bus<2,false>`, `load_bus<4,true>`,
`load_bus<4,false>`, `store_bus<1>`, `store_bus<2>`, `store_bus<4>`, and the
two runner variants `cpu_run_block_impl<false>` and
`cpu_run_block_impl<true>`. There is no template parameter over `BlockOp`.

## Risks / Trade-offs

- [Specialized handlers drift from `cpu_step` semantics] → Keep one handler
  body per op, reuse the existing helpers for complex ops, and compare full
  `Cpu` snapshots in the differential suite after every op.
- [Local-state flush misses a field a helper observes] → Write the full
  `BlockState` to `Cpu` at every sync point, assert field equality in debug
  builds, and cover each sync class with a differential case.
- [Template set grows into per-opcode code bloat] → Fix the set at six loads,
  three stores, and the runner variants; review the symbol/instantiation list
  and reject any `BlockOp` template parameter.
- [Interpreter gain is smaller than 1.12x because helper calls dominate] →
  Measure the tier split first; if helpers dominate, keep the templates and
  stop the local-state work rather than expanding scope. Localizing memory
  proved this boundary: an out-of-line memory handler forced `BlockState`
  spills and halved the interpreter rate.
- [Build time regresses] → Measure the median of three clean builds; if the
  budget is exceeded, reduce runner variants before dropping the width/sign
  templates.
- [Paired runs are still noisy] → Use alternating runs, at least five pairs,
  report min/max, and compare medians on an otherwise idle host; do not claim a
  gain from a single run.

## Migration Plan

1. Land the width/sign templates with the runtime dispatcher unchanged. Build,
   run the differential and CPU suites, and commit separately.
2. Land the local-state runner for the common op set, keeping complex ops on
   `cpu_jit_execute_cached`. Build, run the full suite with the JIT on and off,
   and commit separately.
3. Run the paired throughput and build-time measurements, record the results,
   and only then update any durable floor if the measurement supports it.

Rollback is per stage: reverting the local-state commit restores the previous
interpreter while keeping the memory templates, and reverting both restores the
current `step_cached_op` path. No guest-visible state, save format, or CLI
surface changes, so no migration is needed.

## Open Questions

None that affect the specs, approach, or task breakdown. The exact compiler
inlining choices are left to the implementation and are covered by the
measurement tasks.
