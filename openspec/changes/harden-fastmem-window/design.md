# Design

## Context

See proposal.md for motivation and the delta specs for requirements. Current
state that shapes the approach:

- The guest window reserves exactly 4 GiB (`GUEST_WINDOW_RESERVE`,
  `src/emulator/machine.cpp:319`) as a Windows placeholder reservation or a
  POSIX `PROT_NONE` mmap, maps maximum RAM/BIOS mirror spans as shared views
  of a 2.5 MiB backing, and narrows them with `VirtualProtect`/`mprotect` in
  `bus_sync_window` (`src/emulator/bus.cpp:88`) in lockstep with the bus LUT
  and the `map_generation`/`code_generation` counters
  (`src/emulator/bus.h:80`).
- Windows placeholder splits turn the reservation into many separate
  allocations (view pieces + placeholder gaps). psx tracks only views and
  frees the
  reservation with one `VirtualFree(base, 0, MEM_RELEASE)` after plain
  unmaps, which fails once the base piece has been freed by unmapping.
- JIT spans live in a process-static asmjit allocator; each machine's
  `JitContext` registry (`spans[]`/`sites[]`, caps at `jit_x64.cpp:53`) is
  append-only between full flushes. `code_cache_build` overwrites a block
  slot without retiring its span, and no teardown path flushes spans.
- Host-side RAM writers are inconsistent: sideload bumps `code_generation`
  after its copy (`src/emulator/sideload.cpp:40`); the debug server's write
  path does not. The sideload copy dereferences `bus.ram + physical`
  directly, which is a window guard page when the load extends past the
  active mirror window.
- JIT tiers bake `ram_mirror_size`/`bios_span` as immediates and the
  constant-address tier has no patch slot. Correctness today rests on:
  mapping changes only happen via device stores that end the block
  (`bus.immediate`), and `cpu_run_until` discards compiled code at entry when
  generations changed (`src/emulator/cpu.cpp:1793`). The generated
  block-to-block chain path checks neither.

Constraints from config.yaml apply: arena memory only in the core (the JIT
registries are already fixed arrays inside the arena-allocated `JitContext`),
no exceptions/RTTI, plain functions and data.

## Goals / Non-Goals

**Goals:**

- Make window teardown release the entire reservation on Windows, and pin the
  placeholder constants to the SDK values.
- Make every host-side RAM writer follow the same invalidation rule sideload
  already uses.
- Reclaim JIT spans at safe points so eviction churn and machine churn do not
  leak executable memory or exhaust compilation caps.
- Enforce the mapping-generation invariant at JIT chain boundaries instead of
  assuming it, with negligible fast-path cost.
- Remove needless full JIT discards on same-value mirror writes and
  BIOS-cycle-only changes.

**Non-Goals:**

- Guard pages around the 4 GiB view (a 2 GiB margin on each side, needed when
  JIT address math can overshoot the view; psx computes addresses in
  zero-extended 32-bit `eax`, verified during the audit). Deferred as a
  follow-up hardening
  change; this change instead enforces generations at chain boundaries.
- Trampolines that resume mid-block after a patched fault; the existing
  stub-exits-block model stays.
- Any change to guest-visible memory semantics, cycle costs, or the
  FlushCache/SMC contract (`ps1_docs/kernelbios/file-execute-and-flush-cache.md`):
  DMA-loaded code still relies on the guest flush write.
- A macOS fault handler; macOS keeps the checked tiers and arena fallback.

## Decisions

### D1 - Windows teardown: preserve placeholders, then free every fragment

`guest_window_destroy` (Windows) loads `UnmapViewOfFileEx` from Kernel32
alongside the existing dynamic API loads, unmaps each view with
`MEM_PRESERVE_PLACEHOLDER` (restoring its placeholder piece), then walks the
reservation with `VirtualQuery` from `base` to `base + size`, calling
`VirtualFree(region_base, 0, MEM_RELEASE)` for each `MEM_RESERVE` region.
If `UnmapViewOfFileEx` is unavailable, window creation fails and the caller
keeps the arena fallback, rather than creating a window that cannot be
released. The fallback define for `MEM_PRESERVE_PLACEHOLDER` is corrected to
the SDK value `0x2` (today's `0x80000` is wrong; it is currently inert only
because `<windows.h>` is included first).

Rationale: this sequence was verified empirically against the alternatives.
Plain `UnmapViewOfFile` + `VirtualFree(base, 0)` fails with
`ERROR_INVALID_ADDRESS` and leaks all placeholder fragments; range
`MEM_RELEASE` with nonzero size is invalid. A coalescing tracker
(`MEM_COALESCE_PLACEHOLDERS` + region list) achieves the same end state with
persistent bookkeeping; the query walk needs no new
stored state, is bounded by the ~75 fragments the window itself creates, and
handles any layout the splits produced.

Alternatives considered: tracking every fragment in `GuestWindow`
(more state, must stay in sync with protections); leaking VA as today
(violates the `platform/guest-window` lifetime requirement); `MEM_COALESCE`
joining (needs the region tracker to know what to join).

Lifetimes: `GuestWindow` remains arena-owned; no new allocations. POSIX
destroy is already a single `munmap` and is unchanged.

### D2 - Debugger writes bump `code_generation`

The debug server's RAM write path increments `bus->code_generation` after a
successful write, exactly like the sideload copy. At the next scheduled entry,
the existing generation scan revalidates compiled blocks by instruction words
and discards changed ones ([cpu.cpp:1793](/D:/source/psx/src/emulator/cpu.cpp:1793)).

Rationale: one shared rule for all host writers; no new tracking of which
addresses were written. Cost is one word-scan per compiled block at the next
scheduled entry after a debugger write — interactive path only.

Alternatives considered: invalidate only blocks overlapping the written range
(needs range-to-block mapping the cache does not have; the hash-slot rebuild
under word mismatch already handles the result precisely); bump on every
write vs per-request (per-request batching inside the write helper is enough).

### D3 - Sideload validates against the active mirror window

`psx_exe_load` rejects the load (returns false, no copy) when the window is
active and `physical + size > bus->ram_mirror_size`. Arena-fallback mode
keeps validating against full physical RAM size.

Rationale: the copy target `bus.ram + physical` is window memory; pages past
the mirror window are guards. Rejecting up front turns a host crash into the
existing boot-failure report. The normal path is unaffected: BIOS boot seeds
an 8 MiB mirror and the sideload hook runs before guest code can shrink it.

Alternatives considered: copy through checked `bus_write*` (partial copies
and guest fault flags from a host operation — strictly worse); temporarily
widening the mirror around the copy (mutates guest-visible DRAM_CTRL state
and protections, then must restore — more risk than the failure it prevents).

Hardware note: this is host-side load mechanics only, no guest-visible
hardware behavior changes (`ps1_docs/system/memorycontrol.md` for the
DRAM_CTRL window being validated against).

### D4 - Span reclaim at safe points, compaction at run entry

Compiled spans cannot be released the moment their block is evicted: another
compiled block may chain directly into the evicted span by baked relative
offset, and the fault handler may still match its sites. Reclamation happens
only where no JIT code is executing:

- `CachedBlock` gains a span index (set by `jit_compile` when it publishes a
  span; `-1` when none). `code_cache_build`, before clearing a slot being
  overwritten, calls a new optional backend hook (`retire`) that marks the
  span retired and zeroes its site count so the fault handler ignores it.
- At `cpu_run_until` entry — the existing safe point before `jit_bind`, where
  the generation discard already runs — a new `reclaim` hook releases retired
  spans to the asmjit allocator and compacts `spans[]`/`sites[]`, rebuilding
  `site_start` offsets. Compaction is O(registry) and only runs when
  retirements are pending.
- Machine/JIT teardown (`launch_finish` and the test harnesses' JIT lifetime)
  calls the existing full `flush` hook so a destroyed machine's spans do not
  orphan in the process-static runtime. `machine_destroy` itself does not
  flush: the machine does not own the JIT backend.

Data layout: one retired flag per span (fits existing `JitSpan` padding or a
parallel field), one index field per cached block. All arrays stay the
existing fixed-size arena-owned registries; no heap allocation.

Rationale: scheduled runs are sliced by deadlines, so retirements pending at
any safe point are bounded by one slice's builds, and compaction keeps the
live registry near the working set instead of the historical one.

Alternatives considered: flush-all on every eviction (correct but throws away
all compiled code per eviction); immediate release on eviction (unsafe chain
targets, above); raising caps only (delays exhaustion, leaks allocator memory
in the static runtime). If compaction proves disproportionate during
implementation, the fallback is flush-at-teardown plus reclaim-at-entry
without registry compaction — caps then bound growth between flushes, which
the run-entry discard already triggers on mapping changes.

### D5 - Generation check in the generated chain path

The generated block-to-block chain fast path loads `bus->map_generation`
(through the existing `rbp` bus pointer) and compares it against the value
baked at compile time; on mismatch it exits to the runner exactly like a
chain failure. The C resolver (`cpu_jit_chain`) already revalidates via
`code_cache_lookup`; this closes the generated-code path. A comment at
`bus_rebuild_pages` pins the invariant: mapping changes occur only via
block-ending device stores or between runs.

Rationale: one load + compare per block boundary (blocks are up to 24 ops),
no per-instruction cost, and it converts any future invariant break from a
host crash at a stale direct access into the existing resolver path. The
constant-address tier stays slotless; its entries are covered because no
compiled block can be *entered* under a stale generation.

Alternatives considered: registering constant-tier accesses as patch sites
(codegen surgery for a case the generation check already covers); removing
baked immediates from the segment tier (runtime loads per access — the cost
this design exists to avoid).

### D6 - Mirror-write pinning and dedup

- `bus_set_ram_mirror_size` `CHECK`s the size is a multiple of
  `BUS_RAM_MIRROR_MIN` after clamping. Both in-tree producers already satisfy
  this (DRAM_CTRL decode in `machine_apply_dram_ctrl`, seeds/tests using
  `BUS_RAM_SIZE`/`BUS_RAM_MIRROR_SIZE`); this is a release-critical bounds
  contract per project convention, pinned where the LUT (64 KiB pages) and
  window (1 MiB protection chunks) granularities would otherwise diverge.
- `bus_set_ram_mirror_size` and `bus_set_bios_mirror` return early when the
  value is unchanged, mirroring `bus_set_bios_cycles`. Same-value guest
  writes then cost nothing and do not discard compiled code.
- `bus_set_bios_cycles` stops bumping `map_generation` (keeps
  `code_generation`): cycle costs are re-read at runtime on direct BIOS
  loads, and the code-generation word revalidation already handles fetch-cost
  restamping exactly as it does today. Net effect: a COM_DELAY change no
  longer flushes spans or clears slow-PC marks.

Guest cycle accounting is unchanged in all three sub-items; only host-side
invalidation frequency changes.

## Risks / Trade-offs

- [Windows fragment walk misidentifies a region] → The walk is confined to
  `[base, base+size)` of the window itself, frees only `MEM_RESERVE` regions
  it reports, and stops on any `VirtualQuery` failure (leaking rather than
  freeing wrongly). Covered by a destroy/recreate test (see tasks).
- [Span compaction corrupts site metadata] → Compaction runs only at run
  entry, before binding/execution, and the fault handler ignores retired
  spans meanwhile. The JIT differential suites exercise patching after
  flushes; add a churn test that compiles, evicts, and re-enters patched
  blocks across a reclaim.
- [Debugger bump makes write-heavy debug sessions sluggish] → The cost is one
  entry scan per scheduled run after writes, not per write. Accepted.
- [Sideload rejection changes a boot that used to work in arena mode] →
  Only window mode is affected, and only for loads ending past the active
  mirror — a case that currently crashes the host. The failure is reported
  through the existing boot-failure path.
- [Guard-page margin remains absent] → Address computation stays 32-bit
  `eax`-based by construction; D5 contains stale-generation entry. A future
  JIT change to 64-bit addressing must revisit this (noted as follow-up).
- [COM_DELAY behavior shift] → Dropping the `map_generation` bump means
  patched callsites survive a cycle-cost change. Semantics are unchanged
  (costs re-read at runtime; fetch costs restamp on word revalidation as
  today), but the perf suites should confirm no cycle-count drift.

## Migration Plan

No persistent formats, save states, or guest-visible behavior change; deploy
is the normal build. Land as small independent commits in the order: D1
teardown, D2 debugger bump, D3 sideload validation, D6 pinning/dedup, D5
chain generation check, D4 span reclaim. Each is revertable alone; rollback
restores current behavior (including the known leak/crash edges) with no
state migration.

## Open Questions

- Guard-margin reservation (±2 GiB guards, 8 GiB total window):
  follow-up change or fold in later? Deferrable — D5 covers the stale-entry
  risk without it, and VA cost is the only price.
- Should `machine_destroy` itself flush JIT spans for callers that pair one
  JIT with one machine? Current ownership (launch/harness owns the backend)
  says flush at backend teardown; revisit only if a caller shape makes that
  awkward during implementation.
