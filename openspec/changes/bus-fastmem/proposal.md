# Proposal

## Why

The v2 bus decodes every access with a chain of range comparisons and assembles
multi-byte values byte by byte. Instruction fetch pays that cost on every
instruction, and the width of an access — a compile-time property of the
instruction that produced it — is carried into `bus.cpp` as a runtime parameter,
so the optimizer cannot fold it. Cached stores are additionally deferred through
a four-entry write queue that is observationally inert today but prevents stores
from taking a direct path.

## What Changes

- Replace the address decode for RAM, BIOS ROM, and scratchpad with two page
  tables of host pointers (read and write), 64 KB pages, indexed by the full
  virtual address. A null entry routes to the existing slow path (I/O regions,
  cache control, unmapped accesses); a non-null entry is a direct host access.
- **BREAKING** Remove the write queue and `bus_flush_write_queue`. Cached and
  uncached stores both commit to memory immediately. This deliberately diverges
  from the documented 4-word CPU write queue and will be reintroduced when DMA
  makes store ordering observable.
- Specialize the slow path and its device dispatch on access size so width is a
  compile-time property across the bus boundary, replacing the runtime `width`
  switch in `load_width` / `store_width` / `read_memory`.
- Preserve current observable behavior: aliases, RAM and BIOS mirrors, the
  scratchpad's KSEG1 exclusion and non-executability, ignored BIOS writes, and
  bus errors for unmapped accesses.

Out of scope: recompiler or JIT work, host-MMU fastmem, memory-access timing and
cycle accounting, DMA, and new device implementations. No performance benchmark
or measurement target is added by this change.

## Capabilities

### New Capabilities

None. The bus's observable contract does not gain a new capability; this changes
how an existing one is implemented, plus one requirement the implementation no
longer honors.

### Modified Capabilities

- `emulator/bus`: the "Write queue preserves ordering" requirement is removed
  and replaced by immediate store visibility, because the queue is not
  implemented. All other requirements are unchanged.

## Impact

- `src/v2/bus.h`, `src/v2/bus.cpp`: page tables, pointer-based fast path,
  access-size templates on the slow path, write queue removal.
- `src/v2/cpu.cpp`: fetch/load/store call sites move to the specialized entry
  points; `bus_is_fetchable` is folded into the fetch path.
- `src/v2/machine.cpp`: `bus_init` takes the arena that backs the page tables.
- `src/v2/test_harness.cpp`: `psx_exe_load` no longer flushes a write queue.
- `openspec/specs/emulator/bus/spec.md`: requirement delta.

Hardware behavior is defined by `ps1_docs/system/memorymap.md` (segment layout,
mirrors, scratchpad rules, write queue) and `ps1_docs/system/memorycontrol.md`
(mirror configuration).
