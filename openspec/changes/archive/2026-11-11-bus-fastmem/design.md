# Design

## Context

See `proposal.md` for motivation. The current state that shapes the approach:

- `bus_read8/16/32` and `bus_write8/16/32` are thin wrappers that call a shared
  `bus_read` / `bus_write` with `width` as a runtime parameter. The optimizer
  cannot specialize them because they live in a different translation unit from
  the CPU (`src/v2/bus.cpp` vs `src/v2/cpu.cpp`).
- `read_memory` inlines `load_width`, which switches on `width` once per region
  branch and assembles values byte by byte.
- `Bus` is embedded in `Machine`, which is allocated from the persistent arena.
  `ram`, `bios`, and `scratch` are arena buffers owned by `Machine`.
- v2 has no memory-access timing or cycle accounting, no DMA, and no recompiler.

Constraints: arena allocation only, no exceptions or RTTI, and a stated
preference for plain functions and data over templates.

## Goals / Non-Goals

**Goals:**

- One predictable lookup per memory access with no width switch.
- Width compile-time on the memory path, so a 32-bit RAM load is one typed
  dereference rather than byte assembly.
- Preserve every observable behavior in `emulator/bus` except the write-queue
  requirement being removed by this change.

**Non-Goals:**

- Host-MMU or fault-driven fastmem; no signal/SEH handlers.
- Recompiler, block cache, or self-modifying-code invalidation.
- Memory timing, waitstates, or cycle accounting.
- Templating device (MMIO) handlers on access size.

## Decisions

### D1 — Two page tables of host pointers, indexed by virtual address

`Bus` gains two tables, each `u8*[65536]` (64 KB pages over the full 32-bit
address space), allocated from the persistent arena:

```
  read_page[addr >> 16]   -> host base for RAM/BIOS, or nullptr
  write_page[addr >> 16]  -> host base for RAM, or the discard page, or nullptr
```

Fast path: `base = read_page[addr >> 16]; if (base) return *(u32*)(base + (addr & 0xFFFF));`
Slow path: `bus_read_slow<Width>(bus, addr)`.

Indexing by the **full virtual address** removes the `addr & 0x1FFFFFFF` mask
and the `addr >= 0xC0000000` compare, and encodes the KSEG0/KSEG1 differences
directly in the map: the KSEG1 scratchpad page simply has no mapping, and KSEG2
pages stay null. Same choice as DuckStation's LUTs.

Alternative considered: index by physical address (1 MB tables). Rejected — it
needs the KSEG2 bound check back, needs `is_kseg1` to reject scratchpad via
KSEG1, and cannot express per-segment differences without extra state.

### D2 — 64 KB pages

All fast regions are 64 KB aligned: RAM is exactly 32 pages, BIOS exactly 8,
scratchpad starts at a 64 KB boundary. 64 KB yields 65536 entries per table
(512 KB each) versus 1M entries (8 MB each) at 4 KB. DuckStation accepts ~96 MB
of 4 KB LUTs because it needs six access-size tables plus an isolated-cache set;
two pointer tables do not justify that cost.

Alternative considered: 4 KB pages, which would let the scratchpad be fast. Not
worth 8x the table memory for 1 KB of RAM. See D3.

### D3 — The scratchpad stays a slow page

With 64 KB pages it shares page `0x1F80` with I/O and the GPU, so the page has to
be slow regardless. The slow path handles it:

```
  if (page == 0x1F80 || page == 0x9F80) and (addr & 0xFFFF) < 0x400  -> scratchpad
  page == 0xBF80 (KSEG1)                                             -> no scratchpad
```

This preserves both documented rules without special cases elsewhere: the
scratchpad is reachable by data access only, and not at all through KSEG1
(`ps1_docs/system/memorymap.md`).

Alternative considered: pad the scratch buffer to a full page and map it fast.
Rejected — accesses in `0x400..0xFFF` would read padding instead of reporting a
bus error, contradicting the "Unmapped accesses report bus errors" requirement.

### D4 — BIOS writes go to a discard page

`write_page` maps the BIOS pages to a shared, 64 KB, never-read host buffer
rather than to `nullptr`. Writes land there and are discarded, which is exactly
what `bus_write` does today (it returns without a fault), but without taking the
slow path.

This costs 64 KB of arena memory and removes the need for an
`IgnoreWriteHandler`-style branch in the slow path.

### D5 — Width is a template parameter on the memory path only

Internal entry points become `template <u32 Width> bus_read / bus_write /
read_memory / load_value / store_value`. `bus_read8/16/32` remain the public
API and instantiate them, so no header outside `bus.cpp` changes for this part.

The device callback signature (`BusReadFn = u32(*)(void*, u32, u32)`) keeps its
runtime `width`: it is a function pointer stored in `Region`, and templating it
would multiply `bus_register` and every device handler by three for cold code.

Alternative considered: DuckStation's `MemoryAccessSize` template on every
handler. Rejected for the reason above; the memory path is where the win is.

### D6 — Fetchability follows from the map

Every non-null read page is RAM or BIOS, which are both fetchable, so no flag
array is needed. Fetch uses a dedicated entry point (`bus_fetch32`) that checks
the table first and otherwise calls the slow path with an instruction-fetch
marker.

The only slow-but-fetchable addresses are the SPU and DMA register ranges, which
`bus_is_fetchable` currently special-cases. That rule moves into the fetch slow
path. `bus_is_fetchable` is removed from the public API.

### D7 — Table memory, lifetime, and rebuilds

- Backing store: 2 x 512 KB tables plus 64 KB discard page, from the persistent
  arena. `bus_init` gains an `Arena*` parameter; `Machine` passes its persistent
  arena. The tables are arena-allocated rather than inline in `Bus` so
  `sizeof(Bus)` stays small.
- `Bus` stores `u8** read_page` / `u8** write_page`, not arrays.
- Rebuilt by `bus_init`, `bus_register`, `bus_set_ram_mirror`, and
  `bus_set_bios_mirror`. Nothing calls the mirror setters yet, so rebuild cost
  is a non-issue today.
- Fast pages alias the same host buffers as `bus->ram` / `bus->bios`; no memory
  is duplicated and direct pointer users (test harness, future debugger) stay
  coherent.

### D8 — Drop the write queue

Remove `WriteQueueEntry`, `write_queue`, `write_queue_count`,
`bus_flush_write_queue`, `enqueue_write`, and `flush_queue`. Cached and uncached
stores both call `store_value<Width>` directly.

Rationale: the queue only ever holds cached RAM stores, every read flushes it,
and KSEG1 and device accesses flush it first, so it cannot be observed. It also
reintroduces a runtime `width` on the store side, which is the branch this change
exists to remove.

Accuracy note: `ps1_docs/system/memorymap.md#write-queue` documents a real
4-word CPU write queue, and this change deliberately does not model it. The
previous implementation did not model its observable effects either. It should be
revisited when DMA lands, because DMA reads RAM behind the CPU and would make
deferred stores observable.

## Risks / Trade-offs

- **Typed dereference requires alignment.** `page + (addr & 0xFFFF)` is safe only
  because the CPU checks alignment before calling the bus: a width-4 offset is at
  most `0xFFC`, so a read never crosses the page, and the RAM and BIOS mirror
  tiles stay correct at their boundaries. Enforced with a `DCHECK` in the fast
  path; an unaligned access would read past the page.
- **Endianness.** The fast path reads host-endian, matching little-endian hosts.
  A big-endian host would need `mem_copy`-based loads. v2 currently targets
  little-endian x86-64; note it in `bus.h` rather than adding a branch.
- **Sub-page devices.** A 64 KB page containing both a fast region and a device
  would break the model. Current map has no such page; `bus_register` must
  reject or reject-and-invalidate a region that overlaps a fast page.
- **Write-queue accuracy deviation.** Documented above; reintroduce with DMA.
- **No timing model.** Fastmem changes no timing because none is modeled. The
  table is the natural future home for a per-page access cost, but that is out
  of scope.
- **Slow path unchanged.** Regions, the `0xFFFE0130` cache-control register, and
  bus errors keep their current behavior, so failures stay localized.

## Migration Plan

No on-disk or save-state format is affected. The slow path remains the reference
implementation: leaving every table entry null degenerates to the current
behavior minus the write queue, which gives a single-switch rollback if needed.

## Open Questions

None blocking. Whether `bus_register` should reject or invalidate-overlap is
decided at implementation time by making it a `CHECK`, since no current region
overlaps a fast page.
