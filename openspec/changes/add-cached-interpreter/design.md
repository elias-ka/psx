# Design

## Context

See `proposal.md` for motivation. The current execution path is:

- `cpu_step` fetches one word through the bus page table, decodes fields,
  switches on the primary opcode, executes one handler, publishes a pending
  load, and returns the consumed cycles. `cpu.cpp` already uses a switch rather
  than a function-pointer table.
- `machine_step` calls `cpu_step` and then eleven device entry points on every
  instruction. The timers are already batched at 32 cycles
  (`MACHINE_DEVICE_BATCH_CYCLES`); the other devices stay on instruction time.
- The fast path in `bus.cpp` maps RAM, BIOS, and the RAM mirror directly to host
  pointers. Every RAM write goes through `bus_write*`, including DMA.
- `cpu_step` is the reference for `test_base`, and `machine_step` is the
  reference for the machine tests. Both must keep their current semantics.

Constraints that shape the design:

- The v2 core is arena-based, has no exceptions or RTTI, and uses plain structs
  and free functions. All new storage comes from the machine's persistent arena.
- The high-level emulation goal applies: block-granular interrupts and frame
  edges are acceptable; cycle totals must stay exact in aggregate.
- Hardware references: `ps1_docs/cpu/cpuspecifications.md` (load delay, fetch
  costs, cache control), `ps1_docs/kernelbios/file-execute-and-flush-cache.md`
  (FlushCache), `ps1_docs/system/memorymap.md` (RAM/BIOS ranges),
  `ps1_docs/gpu/timings.md`, `ps1_docs/system/interrupts.md`, and
  `ps1_docs/system/dmachannels.md`.

## Goals / Non-Goals

**Goals:**

- Remove the per-instruction device fan-out by running the CPU until the next
  device deadline.
- Remove per-instruction decode and block-entry overhead for code in RAM.
- Keep the precise `cpu_step` and `machine_step` paths as the reference and as a
  rollback path.
- Keep every existing ROM suite and golden capture passing.
- Produce a reproducible throughput benchmark and a measured ratio.

**Non-Goals:**

- A JIT, recompiler, or host code generation.
- Caching BIOS, scratchpad, or I/O fetches.
- Event-driven timers or a rework of the timer state machine. Timers keep the
  32-cycle batch in this change; the scheduler exposes the hook for a follow-up.
- Dirty-page or per-store invalidation. The guest flush contract is the
  invalidation mechanism.
- Cycle-accurate device timing, GPU/rasterizer work, or v1 changes.

## Decisions

### Two machine paths, one CPU

Keep `cpu_step` and `machine_step` exactly as they are. Add:

- `cpu_run_block(cpu, bus, cache)` for one cached block, and
  `cpu_run_until(cpu, bus, cache, deadline, watch)` for repeated blocks.
- `machine_run(machine, cycle_limit, stop_on_frame)` for the scheduled path.

The frontend, ROM runners, and benchmark use `machine_run`. `test_base` keeps
using `machine_step`. This preserves the existing spec scenarios and provides a
reference implementation for the differential harness.

Alternative rejected: replace `machine_step` outright. It would force every
machine test and timing assertion to change in the same commit and would remove
the comparison baseline.

### Scheduler: absolute deadlines, exact deltas

`cpu->cycles_total` is the master clock. Each device keeps the cycle of its last
service; at a service the delta is `now - last`, so late service cannot drift.
The scheduled deadline is the minimum of:

| Event | Deadline source | Service |
| --- | --- | --- |
| GPU line | `ceil((line_half_cycles - line_accumulator) / 2)` | `gpu_step(delta)`, hblank count, VBlank IRQ, `spu_flush`, `frame_ready` |
| SPU sample | `SPU_SAMPLE_CYCLES - cycle_accum` | `spu_step(delta)` |
| DMA | `min(delay_cycles, irq_delay)` when active | `dma_tick(delta)` |
| Slow devices | `slow_last + MACHINE_DEVICE_BATCH_CYCLES` (32) | `timers_step(delta, hblank_delta)`, `sio0_step(delta)`, `cdrom_step(delta)`, `sync_cdrom_irq` |

Unknown or idle deadlines use `U64_MAX`; a linear minimum over four entries is
cheaper than a heap at this size.

Service order is GPU, slow devices, DMA, SPU, then `interrupts_update_cpu`. The
GPU runs first so timer channel 1 sees the scanline delta. If several deadlines
are due at the same `now`, they are all serviced in that order.

The run loop:

```c
u64 machine_run(Machine* m, u64 limit, bool stop_on_frame) {
    u64 start = m->cpu.cycles_total;
    u64 end = start + limit;
    for (;;) {
        if (m->cpu.cycles_total >= end) break;
        Event e = next_event(m);
        u64 target = e.at < end ? e.at : end;
        RunStop stop = cpu_run_until(&m->cpu, &m->bus, &m->cache, target,
                                     &m->watch);
        if (stop == WatchPc) break;
        if (stop == Immediate) { machine_service_immediate(m); continue; }
        machine_service_due_events(m);   // all deadlines <= now
        interrupts_update_cpu(&m->interrupts, &m->cpu);
        if (stop_on_frame && m->gpu.frame_ready) break;
    }
    return m->cpu.cycles_total - start;
}
```

Blocks are atomic: a block may overshoot a deadline by its own length. The
service uses the true elapsed delta, so the total stays exact and the next
deadline is computed from the updated device state. This is the accepted
block-granular observation.

Alternative rejected: stop the CPU mid-block at a deadline. It complicates
pending loads, delay slots, and the block builder for a few cycles of accuracy
that the high-level goal does not need.

### Block cache layout

The cache is a fixed array of blocks owned by the machine's persistent arena.
It is created once and never allocated during execution.

```c
enum : u32 {
    BLOCK_CACHE_BLOCKS = 4096,
    BLOCK_MAX_OPS = 16,
};

struct CachedOp {
    u32 aux;         // sign-extended imm, absolute target/link, GTE command
    u8 id;           // dense handler id
    u8 rs, rt, rd, sa;
    u8 funct;
    u8 writes_reg;   // 0..31, or 32 for none
    u8 flags;        // delay slot, can fault, is store
    u8 fetch_cycles;
    u8 load_mode;    // immediate, delayed, or cancelled
};                   // 16 bytes with padding

struct CachedBlock {
    u32 pc;          // tag, virtual address
    u32 generation;  // bus code generation at build
    u8 count;
    u8 slot_index;   // delay-slot op index, or 0xFF
    u8 pad[2];
    CachedOp ops[BLOCK_MAX_OPS];
    u32 words[BLOCK_MAX_OPS]; // paranoid verification
};                   // about 336 bytes
```

`4096` blocks is about 1.4 MiB. That covers a game's hot code with room to
spare; the count is a tunable constant. Blocks are direct-mapped by
`(pc >> 2) & (BLOCK_CACHE_BLOCKS - 1)`, with `pc` as the tag. A collision evicts
the old block and rebuilds on demand. Two-way associativity is a follow-up if
measurements show conflict misses; the builder and lookup do not depend on the
mapping policy.

The cache is zeroed at machine creation and never freed before the arena. A
block's `generation` must match the bus generation and its `pc` must match the
fetch address; otherwise it is rebuilt in place.

### Block building

Building is cold code. It uses `bus_fetch32` and the existing `decode_fields`,
then maps `(opcode, funct, rt bits)` to a dense id with static tables. It stops:

- before a registered observation PC;
- after a control transfer **and its delay slot** (if there is no room for the
  slot, it stops before the branch instead);
- at `BLOCK_MAX_OPS`;
- before any fetch that is not main RAM or that faults;
- after `rfe` and after a write to COP0 SR (interrupt-enable changes take effect
  at the next block);
- before an instruction the builder cannot represent.

Precomputed at build time: operand fields, sign-extended immediate, absolute
branch target and `jal` link, GTE command word and its command cycles, the
per-op fetch cost, the register written (if any), and the load-delay mode.

RAM mirror addresses are cacheable. The block's fetch cost is uniform because a
block cannot cross a segment boundary in 16 instructions; KSEG1 RAM fetches cost
7 cycles and KUSEG/KSEG0 fetches cost 1. The tag is the virtual address, so the
same code executed through two aliases produces two blocks with correct costs.

A block entered at a delay slot (a jump into a delay slot, or an early exit) is
not safe for the linear assumption, so `cpu_run_until` falls back to `cpu_step`
when `cpu->in_delay_slot` is set. Normal blocks include their branch's delay slot,
so this is rare.

### Block execution

The runner keeps the per-instruction cycle and pending-load semantics in the
first version. For each op it:

1. sets `cpu->current_pc` to the op's own address (needed for EPC and branch
   targets; the first version sets it for every op);
2. sets `cpu->cycles` to the op's fetch plus fixed command cost;
3. sets `in_delay_slot` for the slot op and clears `delay_next`;
4. dispatches on `op.id` with the precomputed fields, reusing the existing
   handler bodies;
5. commits the pending load exactly as `cpu_step` does and adds the op's cycles
   to `cycles_total`.

Keeping the pending-load publication per op is deliberate: it preserves the
documented load-delay behavior, including the delay-slot cancellation, while the
block still removes decode, the opcode switch, and block-entry overhead. The
static load-delay specialization is a separate step.

Interrupts are checked once at block entry. Devices do not advance inside a
block, so nothing can become pending mid-block. The check first sets
`current_pc` to the block's first instruction, so the interrupt's EPC and
BD refer to that instruction rather than the last op of the previous block.
If a check takes an exception, the block is not entered and the loop looks up
the vector.

A block stops early on an exception, on a store that set `bus->immediate`, or on
a cache-flush write. The next lookup starts at the new `pc`.

### Immediate I/O and DMA

`bus_write_slow` and the machine device wrappers set `bus->immediate` for device
register writes (GPU, interrupts, DMA, SPU, SIO0/CD-ROM via the I/O handler) and
for the cache-control register. The block runner exits after that store.
`machine_service_immediate` then runs `dma_run_pending`, `sync_gpu_irq`,
`sync_cdrom_irq`, and `interrupts_update_cpu` before the next block.

Scratchpad writes do not set `immediate`; the scratchpad is data-only and heavily
used, and it has no device side effects. Stores into RAM do not set it either.

This preserves the existing behavior that a DMA start is visible on the
instruction that writes CHCR, without a scheduler call per store.

### Invalidation: guest flush contract

The bus owns a `code_generation` counter. It increments on:

- a write to the cache-control register at `FFFE0130h`;
- `bus_rebuild_pages` (mapping or mirror changes);
- machine reset;
- a host-side PS-EXE load.

Blocks store the generation and compare it on lookup. There is no eager clearing
and no per-store version bump. A flush written inside a block also sets
`immediate`, so the block exits and the next instruction is fetched from the new
code. `ps1_docs/kernelbios/file-execute-and-flush-cache.md`.

Writes to code without a flush may continue to execute cached blocks, matching
the hardware contract. A debug-only paranoid mode re-fetches and compares the
block's words on each entry; it is used by the differential harness to discover
software that relies on implicit invalidation, not in normal runs.

The first 64 KiB of main RAM is never cached. The kernel patches exception
handlers and other low RAM without always flushing, and the hardware's mirror
behavior makes that work; single-stepping that region keeps the BIOS boot
compatible without per-store invalidation. It is a small, cold region, so the
cache loses nothing that matters.

### Observation PCs

The machine owns a small watch list: the sideload hook at `80030000h`, and the
BIOS TTY call sites at physical `A0h` and `B0h` in both KSEG0 and KSEG1 aliases.
The block builder refuses to include a watch address, and `cpu_run_until`
returns `WatchPc` before executing one. `machine_run` returns to the caller, the
existing pollers run, and the caller acknowledges the watch; the next run
executes that instruction. A watch stop is not a device boundary: the scheduler
services any deadline already passed before returning, so frequent TTY sites
cannot starve the GPU of scanline and VBlank events.

This keeps the sideload handoff and TTY capture independent of block
granularity. It also means the scheduled boot does not need to single-step the
whole BIOS: BIOS fetches are still single-stepped because they are not RAM, so
the TTY sites are observed anyway; the watch list makes the rule explicit and
covers the RAM sideload hook.

### Static load-delay specialization

After the exact block runner is green, the builder can classify each load:

- delay slot does not read the destination -> commit immediately, no pending
  state;
- delay slot reads the destination -> keep the delayed commit;
- delay slot writes the destination -> discard the load.

The builder computes the successor's register reads from its decoded fields.
`LWL`/`LWR` merge against the value the destination had before the load,
including a pending load; the builder marks those cases so the merge base is
preserved. The differential harness and the PeterLemon load/store tests are the
gate.

### Cycle accounting

Fetch costs, data costs, GTE command cycles, and multiply/divide stalls keep
their current formulas. The block charges each op's fetch cost and fixed GTE
cost, and the existing load path adds its data cost. `cycles_total` is updated
per op, as in `cpu_step`, so `muldiv_ready` and `wait_muldiv` see the same
values inside a block. The block's total is the sum of its ops; no cycles are
dropped at a block boundary.

### Test budgets and observation

Instruction budgets in `test_harness` and the CPU/PeterLemon/SPU runners become
emulated-cycle budgets. The old values were approximately cycles for NOP-heavy
loops; budgets for memory-heavy or BIOS-dependent tests are recalibrated from
the measured cycles of a passing run. The runners execute the scheduled path and
stop at the observation PCs, so TTY output and the sideload hook are unchanged.

`test_base` keeps using `machine_step` for the precise machine scenarios. New
tests compare the scheduled path and the block path against the precise path.

### Benchmark

Add `psx2_bench`: a headless target that loads a documented self-contained
PS-EXE (for example a PeterLemon CPU test), runs a fixed cycle budget through
`machine_run`, then repeats on a fresh machine through a `machine_step` loop,
and reports emulated cycles, wall seconds, and the ratio. The workload and
command are documented; the acceptance is a ratio of at least 1.25x on the
reference machine plus no suite regressions. A game profile is manual and
optional; the repository has no game image.

Alternatives rejected: a CI timing gate (flaky on shared machines) and a
wall-clock test inside `psx2_test` (mixes correctness and performance). The
benchmark is reported, not asserted, in CI.

## Risks / Trade-offs

- [Direct-mapped cache conflicts for hot code] -> Keep the mapping policy behind
  lookup/build; add two-way associativity or a larger block count if the
  measurement shows conflict misses.
- [Games that write code without flushing] -> The contract matches hardware.
  The paranoid verifier and the differential runner identify reliance on
  implicit invalidation; add dirty-page invalidation only if a real workload
  breaks.
- [Block-granular interrupt and frame observation] -> Accepted. The overshoot is
  bounded by `BLOCK_MAX_OPS`; the machine spec states the granularity and the
  precise path remains available.
- [DMA starts delayed by a block] -> Device stores set `bus->immediate`; the
  transfer starts before the next block.
- [Scratchpad stores causing false block exits] -> Only device-register stores
  and cache-control writes set `immediate`; scratchpad and RAM stores do not.
- [Observation PC missed by a block] -> The builder excludes watch addresses and
  the runner tests them before every block; a ROM test covers the sideload hook.
- [Pending-load and exception ordering diverge] -> The first block runner keeps
  the existing per-instruction load publication and epilogue; a differential
  test compares `Cpu` state against `cpu_step`.
- [Cache invalidation on reset/host load is forgotten] -> `machine_reset` and
  `psx_exe_load` bump the generation explicitly; the sideload spec covers it.
- [Timer tick cost remains O(cycles)] -> Measure in phase 0. If it dominates,
  event-driven timers are the next change; the scheduler already provides the
  deadline hook.
- [Step-budget calibration changes test runtimes] -> Budgets are converted to
  cycles with a measured factor; timeouts are reported, not silently shortened.
- [Benchmark ratio is machine-dependent] -> Report the ratio and the workload;
  the 1.25x acceptance is for the reference machine, with the precise path as
  the baseline.

## Migration Plan

1. Land the scheduler with `cpu_step` only, the event table, `bus->immediate`,
   watch PCs, and cycle budgets. This is independently shippable and gives the
   fan-out baseline.
2. Add the block cache with exact pending-load semantics and the differential
   harness. Keep `machine_step` and a `machine_run` fallback to `cpu_step` as the
   rollback path.
3. Add static load-delay specialization.
4. Add the benchmark target and record the ratio.
5. Only then consider event-driven timers or dirty-page invalidation.

Rollback is local: the frontend can call `machine_step` again, and
`cpu_run_until` can use `cpu_step` without the cache. No data migration or
persistent format is involved.

## Open Questions

- Which self-contained PS-EXE is the canonical benchmark workload? Use a
  PeterLemon CPU test initially; replace it with a game profile if one becomes
  available.
- Whether the cache should grow beyond 4096 blocks or become two-way. Defer
  until the benchmark and a game profile show occupancy or conflict behavior.
- Whether the 1.25x ratio is the right floor after the phase-1 measurement. The
  spec records it as the acceptance; adjust the spec in a follow-up if the
  measured fan-out share makes a different floor honest.
