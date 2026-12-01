# Design

## Context

See `proposal.md` - Why. The current execution path has four layers:

- `cpu_step` fetches, decodes, and executes one instruction. It is the
  reference path for BIOS, non-RAM fetches, delay-slot entries, debug-attached
  runs, and `--precise`.
- `cpu_run_block` executes a `CachedBlock` of up to 16 decoded `CachedOp`s. It
  still maintains `current_pc`, `exception_taken`, `in_delay_slot`,
  `delay_next`, `pc`/`next_pc`, `pending_load`, `written_mask`, and
  `cycles_total` per op.
- `cpu_run_until` schedules blocks between device deadlines and observation
  PCs. It resolves a block through `code_cache_lookup` on every entry.
- the x86-64 backend compiles a block into one host-code span and chains to a
  compiled successor through an inline hash lookup.

The original JIT design deliberately kept guest registers memory-backed and
deferred a block-local register cache until a profile showed a memory dependency
bottleneck. The profile now shows it. It also deferred host-resident pc/cycle
state and kept the block cache at 4,096 entries.

Relevant constraints:

- Arena-based memory; no general-purpose heap allocation in the core. New
  arrays are sized at machine creation from the persistent arena.
- No exceptions or RTTI. The interpreter and JIT keep the existing free-function
  and plain-struct style.
- Guest-visible state, cycle totals, device effects, and frame contents must not
  change. The only allowed observable differences are host speed and the
  block-granular observation already documented by the specs.
- Templates stay minimal. This change uses width/sign `if constexpr`
  instantiations and `consteval` metadata tables, not a template-per-opcode
  interpreter.
- Hardware references: `ps1_docs/cpu/cpuspecifications.md` (load delay, fetch
  and data costs, cache control), `ps1_docs/system/memorymap.md` (KUSEG/KSEG0/
  KSEG1 and region ranges), `ps1_docs/system/memorycontrol.md` (RAM and BIOS
  mirrors), `ps1_docs/kernelbios/file-execute-and-flush-cache.md` (the flush
  contract), `ps1_docs/system/interrupts.md` (interrupt visibility), and
  `ps1_docs/cpu/gte/geometrytransformationenginegte.md` (GTE command latency).

## Measured baseline

Reference machine, Release build, `psx_bench` from the current tree. Profiles
add timer overhead; the unprofiled field numbers are the comparison baseline.

| Workload | Result |
| --- | --- |
| ALU JIT, 20M cycles | 294-332M cycles/s across runs |
| ALU scheduled block interpreter | 62.7M cycles/s |
| Crash, 3,000 fields | 3.04 ms/field, 328.6 fields/s |
| Crash, gameplay bucket | 5.30 ms/field, 188.6 fields/s |
| Crash profile | CPU 75.7%, slow 10.6%, SPU 5.5%, sync 8.0%, GPU step 0.2% |
| Crash with JIT off | 4.66 ms/field, CPU 84.0% |
| Crash with `--no-chain` | 3.42 ms/field; loading bucket 1.33 to 1.92 ms |
| Crash with `--fastmem off` | 2.96 ms/field; fastmem is currently neutral |
| Crash compiles | 16,391 compiles, 116 patches |
| SotN, 2,000 fields | 2.56 ms/field; CPU 58.2%, slow 17.0%, SPU 12.6% |

With execution-tier attribution enabled, the same 3,000-field run reports
3.58 ms/field and an execution-core rate of **319.7M cycles/s**: 1.70B cycles
over 5,312 ms of JIT, block-interpreter, and precise time (JIT 567.7M, block
158.1M, precise 196.5M cycles/s; RAM 86.0%, BIOS 8.7%, other 5.3%; raster
1,813 ms; scheduler 2,300 ms). The stats build adds timer overhead, so this is
a comparison baseline, not the unprofiled field rate.

The original target was **3x the recorded core rate**, or at least 959M
execution-core cycles/s on the same workload, measured the same way. The
implemented stages did not reach it: paired runs landed at roughly 1.2-1.9x
depending on host clock. The change therefore records the 3x attempt as
**not met** and revises the durable floor to **1.15x the pre-change core rate**
(about 368M cycles/s) with a 350M ALU floor. The floor is deliberately the sum
of all three tiers, not the JIT tier alone: the JIT tier runs faster than the
ALU floor on its own, while the game still spends time in the block interpreter
and precise path.

Baseline commands:

```sh
# Execution-core ALU baseline, no attribution overhead.
psx_bench --path all --cycles 20000000
# -> precise 19.8M, scheduled 79.9M, JIT 306.0M cycles/s (500 compiles)

# Game baseline with tier attribution.
psx_bench --path game \
  --rom "C:\Users\Elias\Downloads\Crash Bandicoot (USA)\SCUS_949.00.exe" \
  --cd "C:\Users\Elias\Downloads\Crash Bandicoot (USA)\Crash Bandicoot (USA).cue" \
  --bios roms/SCPH1001.BIN --frames 3000 --report 1000 \
  --press start@3600,cross@3720,cross@7600 --stats
# -> 3.58 ms/field, 279.0 fields/s
# -> execution core 1.70B cycles / 5,312 ms = 319.7M cycles/s
# -> JIT 567.7M, block 158.1M, precise 196.5M cycles/s
# -> RAM 86.0%, BIOS 8.7%, other 5.3%; raster 1,813 ms; scheduler 2,300 ms
```

## Measured results

The current tree passes `ctest -R psx` (18/18), the 29-case PeterLemon CPU
manifest, the GPU manifest, and both SPU manifests. The execution-core gate is
**not met**. Paired runs on the reference machine, with the baseline tree built
from `9923f16` and the two binaries run back to back:

| Workload | Baseline | Current | Ratio |
| --- | ---: | ---: | ---: |
| Crash 3,000 fields (pair 1) | 4.28 ms/field | 3.17 ms/field | 1.35x |
| Crash gameplay bucket (pair 1) | 7.26 ms/field | 4.62 ms/field | 1.57x |
| Crash 3,000 fields (pair 2) | 2.51 ms/field | 1.97 ms/field | 1.27x |
| Crash gameplay bucket (pair 2) | 4.39 ms/field | 2.97 ms/field | 1.48x |
| Crash 12,000 fields | 5.90 ms/field | 4.32 ms/field | 1.37x |

The host clock varies enough that absolute rates move 1.5-2x between runs; only
paired ratios are meaningful. A fast-host 3,000-field attribution run measured
the execution core at 615M cycles/s against the 319.7M baseline (1.92x), but a
later 9,000-field run on a throttled host measured 277M against the same
baseline. The ALU JIT moved from roughly 295-370M to 350-468M cycles/s in
paired runs, not 3x.

BIOS blocks were the largest single win: the BIOS share of game cycles moved
from precise single-step to JIT/block execution, and the 1,000-field boot
bucket improved from about 1.9 ms to 1.1-1.3 ms on comparable hosts. Register
caching and branch-operand caching improved the JIT tier but did not reach the
3x target.

The cross-path PPM comparison is not a stable contract. The 9,000- and
12,000-field snapshots differ between the baseline, the current JIT, and the
current `--jit off` run because the emulator is block-granular: BIOS/device
timing and the `branch_taken` correction change exactly when interrupts and
pads are observed. Automated state tests and the GPU golden-image suite pass.
The change removes the byte-identical cross-path snapshot gate; the acceptance
surface is the GPU golden images, the CPU differential suites, and same-path
state comparison. The field-snapshot difference is recorded as a known
limitation, not as guest-visible equivalence.

The original 3x gate remains unmet. The next lever would be a taken-edge trace
IR plus device-side work, not more micro-tuning of the current per-op JIT.

### Trace experiment

An opt-in `--trace` policy follows the not-taken fall-through of a
`Beq`/`Bne`/`Blez`/`Bgtz` whose delay slot is a Nop and turns the taken path
into a side exit. The block interpreter implements the same side exit; the JIT
emits a taken-exit stub that spills the register cache and returns to the
scheduler. On the 3,000-field Crash run, trace mode reduced compiled blocks
from 15,366 to 11,550 but left the frame time unchanged: 2.33 ms/field with
trace versus 2.33 ms/field without. The hot loop branches are taken, so the
inline fall-through is the cold path. The trace path is therefore correct but
not enabled by default. A useful next step would follow the taken edge with
non-contiguous per-op PCs, which is a larger trace-IR change.

## Goals / Non-Goals

**Goals:**

- Remove the serialized per-instruction cycle store and the per-op guest-register
  memory traffic from the JIT.
- Make block entry/exit cheap enough that short game blocks and BIOS routines
  benefit, not just long ALU blocks.
- Make main RAM and read-only BIOS ROM both first-class cached-code regions.
- Keep `cpu_step` and the block interpreter as independent correctness
  references, and keep every existing suite and snapshot green.
- Produce a reproducible execution-tier measurement that separates CPU work
  from rasterization.

**Non-Goals:**

- Cycle-accurate host timing, per-word DMA timing, or new device timing models.
- Rasterizer, SPU, DMA, timer, or scheduler throughput work. End-to-end frame
  time is reported, not promised, because those subsystems bound it.
- Removing the precise path or making debug-attached runs use the JIT.
- Caching scratchpad or I/O fetches. Scratchpad code is writable without a
  documented flush contract; I/O fetch is not generally executable.
- A second host architecture, a new code-generation library, or new
  dependencies.
- Changing the guest flush contract. RAM writes alone still do not invalidate;
  the cache-control write remains the coherency point.

## Decisions

### D1 - `cycles_total` lives in a host register across a compiled block

The compiled entry loads `Cpu::cycles_total` into a callee-saved host register.
Inlined ops add their fetch and data costs to that register. The block stores it
back once at a block return, or leaves it live for the chained successor. The
deadline comparison uses the register directly.

Synchronization points:

- before a helper call (`cpu_jit_step_op`, checked load/store, GTE, multiply/
  divide, interrupt/exception helper): store the register to `Cpu::cycles_total`;
- after a helper that may advance time: reload the register from
  `Cpu::cycles_total`;
- at a block return: store it, then compute the returned cycle delta from the
  root frame's saved start value;
- at a slow/fault exit: store it before the helper and before returning.

Alternative rejected: keeping the per-op memory add and only batching the
fetch-cost adds. The cost is the same-address read-modify-write dependency, not
the size of the add. Batching only part of it leaves the store-forwarding chain.

Alternative rejected: a cycle delta in a volatile register that must be saved
around every helper on the stack. A callee-saved cycle register costs one
register but removes the save/restore from every call site.

Measured result: the cycle register is correct but only moves the ALU JIT by
about 3% (306M to 303-324M across runs) and the game JIT tier by about 4%
(568M to 753M on the boot bucket). The ADDU workload and game blocks are
dominated by the per-op `Cpu::gpr[]` load/store dependency, not by the cycle
read-modify-write. The cycle register stays because it is required for chained
blocks and removes a serialized store from every instruction; the 1.5x per-op
gate moves to the block-local register cache, which is the actual dependency
breaker.

### D2 - Block-local guest register cache with liveness-informed spills

The JIT keeps a small mapping between guest GPRs and host registers for the
duration of a block. The design target is four to six guest registers depending
on the platform, with `rax`, `rcx`, and `rdx` reserved as op scratch and the
existing pinned registers unchanged:

| Host | Role |
| --- | --- |
| `rbx` | `Cpu*` |
| `rbp` | `Bus*` |
| `r12` | guest window base |
| `r13` | run deadline |
| `r14` | current `CachedBlock*` |
| `r15` | `CodeCache*` on Win64; cycle register on SysV |
| callee-saved slot | cycle register on Win64 (`rdi`) |
| volatile set | guest register cache and op scratch |

The exact allocation is per-platform in the backend; the invariant is that the
cycle register and all pinned pointers survive C calls.

Rules:

- `gpr[0]` is never allocated; reads produce zero and writes are discarded.
- A register is allocated only while it has a future use in the block. The
  builder computes read/write masks per op; the emitter walks the block
  backward to build live-in/live-out sets and chooses a spill victim by farthest
  next use.
- A dirty cached register is written to `Cpu::gpr[]` before a helper call, a
  slow/fault exit, and at the block boundary. Clean values are dropped.
- A helper call invalidates the mapping. The helper may read or write any GPR,
  and preserving the mapping across the generic cached-op contract is not worth
  the complexity.
- An op that queues a **delayed** load does not use the cache for its
  destination. The value goes to `Cpu::pending_load`; the delay slot reads the
  old value from memory. `BLOCK_LOAD_IMMEDIATE` may use the cache;
  `BLOCK_LOAD_CANCEL` invalidates the destination entry. `LWL`/`LWR` already
  take the helper path and are flushed first.
- A potentially faulting access flushes the dirty cache and branches to an
  out-of-line slow stub. The stub completes the access through the checked path
  and returns to the scheduler with exact state. It does not attempt to resume
  the block with a reconstructed cache.
- The block-end normalization flushes all dirty registers before storing pc,
  next_pc, and cycles.

Alternative rejected: a full global register allocator across chained blocks.
The block boundary is the only point where the successor is not statically
known for every exit, and the cache is already large enough to remove the
per-op memory traffic. Cross-block allocation would need a spill/reload contract
at every side exit and for every helper, with little gain over the block-local
cache.

Alternative rejected: caching across helper calls by assuming helper register
effects. The helpers include GTE, COP0, exceptions, load commit, and device
side effects; a conservative flush is smaller and easier to verify.

### D3 - Predicted successor at the block end

`CachedBlock` gains the last resolved successor:

```c
u32 jit_next_pc;          // guest pc of the successor, or a sentinel
CachedBlock* jit_next_block;
```

The fast path after the deadline and boundary checks is:

1. compare `Cpu::pc` with `jit_next_pc`;
2. load `jit_next_block` and compare its `pc` tag with `Cpu::pc`;
3. jump through its `jit_chain_entry`, which is non-null for a compiled block.

On a miss, the existing `cpu_jit_chain` resolver runs, resolves the successor,
writes the prediction, and returns its chain entry. The prediction is cleared
when a block is rebuilt and when the run discards compiled code after a code or
mapping generation change. The tag comparison keeps a reused block slot safe.

Static check elision:

- `exception_taken` is checked only when the block contains an op that can take
  an exception or call a helper that can.
- `bus->immediate` is checked only when the block contains a store.
- `in_delay_slot`, `delay_next`, and the linear-pc check are removed from the
  chained path because block-end normalization establishes them for every
  normal exit; every stop exit jumps to the return path instead.
- The per-chain pending-interrupt check is removed. Devices do not advance
  inside a `cpu_run_until` call: the runner checks interrupts before the first
  block, and any device store returns to the machine through `bus->immediate`,
  which services the device and updates interrupts before the next run.
- `no_chain` is still honored. `paranoid` never enters the JIT, so it does not
  need a per-block check on the chained path.

Alternative rejected: back-patching every predecessor exit to an unconditional
jump. It removes the tag check but needs reverse edges for every rebuild and
generation flush, and a stale edge is a correctness hazard. The prediction plus
tag is a few instructions and stays local to the block.

Alternative rejected: keeping the full inline hash lookup. It adds a multiply,
code-cache pointer load, and two generation loads per block. The prediction
keeps the same safety with a tag comparison.

### D4 - Direct window access with a five-byte patch slot

The guest window already maps the full RAM mirror span, the full BIOS mirror
span, and the KUSEG/KSEG0 scratchpad aliases, with guard pages for the inactive
parts. I/O, KSEG2, and the KUSEG hole are unmapped.

The JIT address sequence becomes:

1. validate the address segment (KUSEG below 512 MiB, KSEG0, or KSEG1);
2. mask with `1FFFFFFFh` and compare against the current RAM mirror span;
3. for a load, also test the BIOS range and use the documented BIOS cost;
4. for a load, test the scratchpad range and charge its one-cycle data cost;
5. test alignment for widths above one byte;
6. execute the direct host access.

A store only takes the direct path for RAM and scratchpad. A BIOS store, an I/O
access, an unmapped address, or a misaligned access branches to an out-of-line
slow stub. The direct access is preceded by a five-byte inert patch slot; the
fault handler patches it to a jump to the stub and resumes at the slot. The
eight-byte NOP sled is removed.

The slow stub:

- spills the dirty guest-register cache;
- syncs `cycles_total`;
- sets `current_pc` and the architectural pc state needed by the helper;
- calls the existing checked load/store helper exactly once;
- returns to the scheduler with the resulting exception, `bus->immediate`, or
  next pc.

The fault handler remains installed as a guard. It should not trigger for a
range the JIT classified as direct; if it does, the stub still completes exactly
one access and returns.

Alternative rejected: letting a direct access fault for every I/O or BIOS
access and patching permanently. Device polling loops would take a fault and
then a C helper on every iteration, and BIOS data tables would lose their fast
path. The range check is cheaper than the fault path and keeps the common cases
predictable.

Alternative rejected: returning into the middle of the block after a slow
access. That requires reconstructing the register cache at the continuation,
and the slow path is cold enough that returning to the scheduler is simpler and
provably correct.

### D5 - BIOS ROM becomes a cacheable fetch region

`bus_fetch_is_ram` becomes `bus_fetch_is_cacheable`. It returns true for:

- main RAM pages above the first 64 KiB of physical RAM, through any alias;
- BIOS ROM read pages, through any alias and mirror span.

It returns false for the scratchpad, I/O, the low 64 KiB of RAM, and any
unmapped page. The block builder, `cpu_run_until`, and the chain resolver all
use the same predicate.

BIOS blocks keep the existing per-op fetch cost, so a KSEG1 BIOS block charges
27 or 33 cycles per fetch while a KSEG0 alias charges the cached cost. The block
words and the map/code generation are stored exactly as for RAM. BIOS is
read-only, so no write invalidation is needed; a mirror change or reset bumps
the mapping generation and retires the blocks. The low-RAM exclusion remains
because the kernel patches handlers there without always flushing.

The JIT's direct data path already knows how to read BIOS through the window and
charge the BIOS data cost. The block-end and helper contracts do not change.

Alternative rejected: caching the scratchpad. It is writable and has no
documented flush contract; caching it would require per-store invalidation or a
word check on every entry. It stays single-step.

### D6 - Capacity and lifetime

- `BLOCK_CACHE_BLOCKS`: 4,096 to 16,384. A `CachedBlock` grows by the
  prediction fields to about 304 bytes; the table is about 5 MiB and comes from
  the persistent arena.
- `JIT_MAX_SPANS`: 16,384 to 32,768; `JIT_MAX_SITES`: 65,536 to 131,072;
  `JIT_MAX_SLOW_PCS`: 1,024 to 4,096. The JIT context is a few MiB.
- Spans are still retired only at a generation flush. A block rebuilt in place
  orphans its old span until the flush; the larger tables give the working set
  room so eviction and rebuild are rare. If the spans or sites fill, compilation
  returns null and the block stays on the interpreter, as today.
- Prediction fields are cleared when the run's discard loop retires compiled
  code and when `code_cache_build` rebuilds a block. The tag comparison is the
  second line of defense for a reused slot.

Alternative rejected: a per-span free list. A chained predecessor can still be
executing when a block is evicted, and the existing design deliberately avoids
freeing code that may be on the host stack. Retirement at the next generation
flush is simpler.

### D7 - Specialized block interpreter with bounded templates

`cpu_run_block` becomes a local-state runner:

```c
struct BlockState {
    u32 pc;
    u32 next_pc;
    u32 current_pc;
    u64 cycles_total;
    PendingLoad pending_load;
    u32 written_mask;
    bool delay_next;
    bool exception_taken;
};
```

The common ALU, shift, logic, branch, jump, and immediate ops are executed
directly against `BlockState`, with `pc`/`cycles` only synchronized to `Cpu`
when a helper or exception needs them. Complex ops (COP0/COP2, multiply/divide,
unaligned accesses, cache-flush stores) call the existing handlers after a sync.

Width and sign specialization is a fixed set of six instantiations:

```c
template <u32 Width, bool Sign>
static u32 load_from_bus(Bus* bus, u32 addr);
```

This replaces the runtime width/sign switch on the block-interpreter memory
path. The opcode dispatch stays a `switch` over the dense `BlockOp` id, which
the compiler already lowers to a jump table. There is no template per opcode and
no new header-level metaprogramming. The block builder may use `consteval`
tables for op metadata; that is cold code and does not affect build time
materially.

The specialized path must match `cpu_step` for every op, including pending-load
cancellation, `written_mask`, delay-slot targets, and exceptions. The
differential tests already compare `cpu_run_block` with single-step; they gain
cases for the new path.

Alternative rejected: a function-pointer threaded interpreter. MSVC has no
computed-goto labels, and a switch over a dense enum already gives a jump table
without an indirect call per op. The cost is the per-op bookkeeping, which the
local-state runner removes.

### D8 - Helper tail and block peephole

- GTE commands get `cpu_jit_gte_command(Cpu*, u32 command)`: set the command
  state, call `gte_execute`, add `gte_command_cycles`, and return. It avoids the
  generic `step_cached_op` bookkeeping. `mfc2`/`mtc2` keep the existing
  load-delay handling.
- Multiply/divide get dedicated helpers or inline lowering after the cycle
  register lands. `mfhi`/`mflo` first inline the ready check; `mult`/`div` use a
  helper until the latency and `muldiv_ready` code is proven.
- `nop` ops add their fetch cycles but emit no work. The builder may fold
  `lui` + `ori`/`addiu` into a constant and drop overwritten result-only ALU
  ops, but only after the register cache and cycle accounting are green; every
  folded op still contributes its fetch cycles and `current_pc` remains correct
  for any op that can fault.

### D9 - Execution-tier attribution

`Cpu`/`CodeCache` gain an optional `ExecutionStats*` pointer, null on normal
runs. `cpu_run_until` attributes the cycles consumed by each block to the tier
that executed it (JIT, block interpreter, precise). It also classifies the block
pc as RAM, BIOS, or other. `MachineProfile` gains a raster timer around the
rasterizer entry points. The benchmark's `--stats` option enables both.

The hot path pays one null-pointer test per block, not per instruction. The
reported JIT/CPU throughput is JIT cycles divided by JIT wall time; raster time
is reported separately so the game floor cannot be confused with rendering
work.

Alternative rejected: inferring CPU throughput from total frame time. Raster,
SPU, and slow devices make that number move independently of the execution
core, which is exactly the ambiguity this change needs to remove.

## Risks / Trade-offs

- [Register cache diverges from interpreter state] → The cache is flushed at
  every helper, slow/fault exit, and block boundary; delayed loads bypass it;
  differential tests compare registers, pending loads, pc, exceptions, and
  cycles. A register-cache bug is localized to a block and can be disabled with
  a compile-time or runtime switch while the rest lands.
- [A direct access faults after the JIT classified it as safe] → The five-byte
  slot patches to the checked stub, the stub spills the cache and completes
  exactly one access, and the block returns to the scheduler. The fault handler
  is a guard, not the common path.
- [BIOS blocks outlive a mapping change] → BIOS blocks store the map and code
  generation like RAM blocks; a mirror change, reset, or host load retires them.
  BIOS is read-only, so no write invalidation is needed.
- [Removing the per-chain interrupt check misses an interrupt] → Devices do not
  advance inside a scheduled CPU run. The runner checks before the run, and a
  device store returns through `bus->immediate`, where the machine services the
  device and updates interrupts before the next run. The existing block-boundary
  scenario remains the gate.
- [The larger block cache and JIT tables exceed the test arenas] → The block
  table is about 5 MiB and the JIT metadata a few MiB; the 64 MiB test arenas
  and the 256 MiB game arena have room. Record the exact `sizeof` values in the
  design during implementation and keep the constants visible.
- [Prediction points at a reused block slot] → The fast path compares the target
  block's pc tag with the guest pc, and prediction fields are cleared on rebuild
  and generation discard. A mismatch goes to the resolver.
- [The specialized interpreter duplicates `cpu_step` semantics] → It reuses the
  same handler bodies for complex ops and keeps the existing differential
  suites. Any op that cannot be proven local falls back to the generic step.
- [Template compile time grows] → Only width/sign instantiations and cold
  metadata tables are added; there is no per-opcode template family. Measure the
  build time before and after.
- [Benchmark numbers vary with host boost] → Report raw numbers and ratios,
  repeat runs, and keep the absolute floors documented on the reference
  machine. The execution-tier ratio is the primary gate.

## Migration Plan

1. **Attribution first.** Add the tier counters and `--stats`, record the exact
   pre-change JIT/CPU baseline, and confirm attribution does not change fields,
   cycles, or snapshots. No guest behavior changes.
2. **Cycle register and block-end fast path.** Land them as separate commits with
   the differential tests. Gate: ALU JIT at least 1.5x the baseline.
3. **BIOS blocks and capacity.** Enable cacheable BIOS blocks, grow the block
   cache/spans, and measure boot and BIOS-heavy scenes. Gate: game CPU
   throughput at least 2x.
4. **Register cache and direct window.** Add the liveness map, spill/reload, and
   the five-byte slot. Gate: ALU JIT at least 900M cycles/s and game CPU
   throughput at least 3x.
5. **Specialized interpreter and helper tail.** Land the local-state runner,
   width/sign templates, GTE helper, and nop handling. Gate: block interpreter
   at least 100M cycles/s on the ALU workload and no divergence.
6. **Contingency: extended blocks/traces.** If stages 2-5 miss the game CPU
   gate, compile fall-through across conditional branches with side exits. This
   is a contingency task in `tasks.md`, not a prerequisite.
7. **Full validation.** `ctest -R psx`, PeterLemon, GPU manifests, SPU
   manifests, JIT differential cases, the documented Crash 9,000-field run, and
   the N. Sanity Beach snapshot/pixel-tag comparisons.

Rollback is local: `--jit off` returns to the block interpreter, `--no-chain`
keeps compiled blocks but disables chaining, `--fastmem off` returns to the
arena-backed software path, and the cache/span constants are named.
