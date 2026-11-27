# Design

## Context

See `proposal.md` - Why. This change follows `add-r3000-jit` and replaces the
phase-3 software fast path's segment and range check with a direct host access
through a per-machine guest window. The source handover is kept verbatim in
`references/fastmem-handover.md`; this design adapts it to the current code and
corrects the integration gaps.

Current state that shapes the approach:

- `Bus` holds two 64 KiB-page tables indexed by virtual address. RAM, BIOS, and
  scratch are arena buffers passed to `bus_init`, and the page tables point at
  those exact buffers.
- `bus_rebuild_pages` bumps `code_generation` on RAM/BIOS mirror changes, reset,
  registration, and host load. A cache-control write bumps it separately and
  sets `bus->immediate`.
- There is no `machine_destroy` or `bus_destroy`; tests and the benchmark destroy
  machines by destroying their arena.
- The JIT change introduces `r12 = bus->ram`, a software RAM/BIOS fast path, and
  a segment check that rejects the KUSEG hole and KSEG2. This change replaces
  that check with guard pages and direct access.

Hardware references: `ps1_docs/system/memorymap.md` for the address map,
`ps1_docs/system/memorycontrol.md` for `DRAM_CTRL` and the DEV2 window, and
`ps1_docs/kernelbios/file-execute-and-flush-cache.md` for the flush contract.

## Goals / Non-Goals

**Goals:**

- Provide a per-machine 4 GiB guest window whose host address is
  `fastmem_base + guest_va`.
- Make the window and the existing bus LUT address the same physical bytes.
- Let the JIT perform direct RAM and ROM reads/stores and recover the guest
  address from a fault.
- Patch a faulting callsite to a checked slow path and resume the same guest
  instruction.
- Keep the window optional: no window, disabled fastmem, or a non-JIT build all
  use the existing checked path.
- Release window resources with the machine.

**Non-Goals:**

- SMC page protection or dirty-page invalidation.
- JIT instruction fetch from BIOS, scratch, or I/O.
- ARM64, macOS, 16 KiB host pages, or multi-threaded machine execution.
- Changing the checked LUT path or the interpreter's memory semantics.
- A performance guarantee; fastmem is a measured optimization.

## Decisions

### D1 - Virtual 4 GiB window, not a physical 512 MiB window

The window reserves 4 GiB of host virtual address space per machine and maps the
guest virtual address directly at `base + guest_va`.

```
0x00000000  RAM 2 MiB x4 mirror window                RW
0x00800000  guard, grows or shrinks with DRAM_CTRL
0x1F000000  EXP1                                      guard
0x1F800000  scratch, 1 KiB valid in a 4 KiB page       RW but checked
0x1F801000  I/O, 4 KiB                                 guard
0x1F802000  DEV8, 8 KiB                                guard or RO all-ones
0x1FA00000  EXP3                                       guard
0x1FC00000  BIOS 512 KiB x8 when the DEV2 mirror is on RO
0x20000000  KUSEG hole                                 guard
0x80000000  KSEG0 views, same pages but no scratch     same protection
0xA0000000  KSEG1 views, same pages but no scratch     same protection
0xC0000000  KSEG2                                      guard
```

Guest VA is the host offset, so generated code uses one register, a fault
address is `fault - fastmem_base`, and the invalid segments fall out of the map
without per-access comparisons. The guard pages are also what make the JIT's
first-fault patching work for I/O, KSEG2, and unmapped addresses.

A physical 512 MiB window was rejected: it still needs segment checks, it cannot
represent KSEG2 and the KUSEG hole without a sparse map, and the fault handler
would need to reconstruct the segment. A LUT-only design is the status quo and
keeps the per-access overhead this change is meant to remove.

The map is exact only when the host page size is at most 4 KiB. A larger page
size leaves `fastmem_base` null and keeps the checked path. The large EXP1 and
EXP3 dummies are guards, not all-ones mappings; the checked slow stub returns
all ones, which is cheaper than backing 10 MiB of read-only data. DEV8 is small
enough to map if it measures well.

### D2 - The window owns the canonical RAM, BIOS, and scratch backing

This is the largest integration change. The LUT and the window must address the
same physical bytes, so RAM, BIOS, and scratch cannot be arena buffers plus a
separate section. They become views of a shared section (Windows pagefile
section; Linux memfd or `shm_open`), and `bus->ram`, `bus->bios`, and
`bus->scratch` point into the window.

`machine_create` therefore:

1. tries to create the `GuestWindow` and its backing;
2. obtains the RAM, BIOS, and scratch views from it;
3. copies the configured BIOS into the BIOS view;
4. passes the views and the window pointer to `bus_init`.

If window creation fails, it allocates the three buffers from the arena and
passes a null window, preserving today's behavior. The window-only mode and the
arena fallback must be selected at machine creation, before any guest code runs.

`machine_reset` zeroes `bus->ram` and `bus->scratch` through the views, so every
alias observes the reset. The BIOS is not zeroed on reset.

Lifetime: add `machine_destroy(Machine*)`, which calls `bus_destroy` to unmap
views, close the section or file handle, and release the reservation, then
returns. The session, benchmark, and test harnesses must call it before
`arena_destroy`. A `GuestWindow` struct (base, reservation size, backing handle,
view pointers, host page size) lives in `Bus` or `Machine`; the struct is
arena-allocated, the OS resources are not. An arena destructor hook is a possible
alternative, but an explicit `machine_destroy` is easier to audit and keeps the
foundation unchanged.

`--fastmem=off` and `PSX_BUILD_FASTMEM=OFF` use the arena buffers and no window.
The JIT then uses the phase-3 software path with the segment check.

### D3 - Bus surface

The existing LUT, `bus_read*`, and `bus_write*` stay unchanged. They serve the
interpreter, the debug server, the slow stubs, and the no-window fallback. Add:

```c
u8*  bus_fastmem_base(Bus const* bus);
bool bus_can_fastmem(Bus const* bus, u32 addr, u32 width, bool write);
u32  bus_read_checked(Bus* bus, u32 addr, u32 width);
void bus_write_checked(Bus* bus, u32 addr, u32 value, u32 width);
```

`bus_can_fastmem` is true for RAM at any alias and width, and for BIOS reads.
It is false for scratch, I/O, KSEG2, the KUSEG hole, and BIOS writes. The
scratchpad stays on the checked path because its 1 KiB valid range shares a
4 KiB host page; a direct access would make the 3 KiB tail look like scratch.
BIOS writes stay checked so they reach the discard behavior.

Constant guest addresses use `bus_can_fastmem` at compile time. Dynamic
addresses use a direct access plus a patch slot, and the fault handler decides
at run time.

### D4 - JIT emission and patch slots

When the window is active, `r12 = fastmem_base`; generated RAM and ROM accesses
are a direct `[r12 + rax]` with `rax` holding the zero-extended 32-bit guest
address. When the window is null, `r12` remains `bus->ram` and the phase-3
software path runs.

Each dynamic memory access reserves a fixed 16-byte patch slot. The slot must
not clobber the guest address register. The implementation emits a `jmp rel32`
to the per-callsite stub because the stub lives in the same code span; this is
shorter than `mov r11, imm64; call r11`, needs no stack adjustment, and leaves
`rax` holding the guest address.

The per-callsite stub is generated with the block and embeds the metadata:
guest PC, width, sign, write flag, destination or source register, load mode,
and the continuation address. The metadata table also records the host PC range
so the fault handler can find the callsite.

Cycle accounting matches the JIT change:

- a fast RAM load adds the same data cost as the checked path (7 total, or +6
  after the fetch);
- stores keep the fetch-only cost of the current `store_mem`;
- the slow stub flushes `r13` to `cycles_total`, sets `current_pc`, calls the
  checked access, adds the checked data cost, and reloads `r13`;
- the slow stub checks `bus->fault` (raise the guest exception and leave the
  block) and `bus->immediate` (leave the block after a device store).

Load delay follows the JIT change's phase-3 specialization. The first version
mirrors `pending_load`; the stub commits or cancels according to the recorded
load mode.

`paranoid` mode and a non-JIT build bypass fastmem entirely.

### D5 - Fault handler and patch-and-retry

Install one process-wide handler: a vectored exception handler on Windows and a
`sigaction(SIGSEGV)` handler with `SA_SIGINFO` on Linux. It checks, in order:

1. the fault address is inside the current machine's window;
2. the faulting thread is the emulation thread (thread-local machine state; the
   SDL frontend runs the machine on a worker thread);
3. the host PC is in a recorded fastmem callsite;
4. no nested handler is active.

It patches the slot to call the per-callsite slow stub, marks the guest PC in the
slow-PC set, and resumes at the same instruction. The patched instruction
re-executes and calls the stub. No register recovery is needed because the guest
address is still live in `rax`.

Patching must not take a page-protection change in the handler. The JIT uses
asmjit's dual mapping, so the handler writes through the block's `Span::rw`
alias while execution uses `Span::rx`. On Linux this keeps the handler to a plain
store plus bookkeeping, which is as close to async-signal-safe as the design
gets. The slow stub runs in normal context after the handler returns. Non-window
faults chain to the previous handler.

The slow stub:

- calls `bus_read_checked` or `bus_write_checked`;
- commits the value according to the load mode;
- raises the guest exception when `bus->fault` is set;
- exits the block after a store that set `bus->immediate`;
- otherwise jumps to the recorded continuation.

The current backend uses `cpu_jit_load`/`cpu_jit_store` as those checked
wrappers, keeps `cycles_total` in memory, and folds the checked data cost from
`Cpu::cycles` into it exactly once. `r13` is the run deadline in this backend,
not a cached cycle total.

### D6 - Mapping and flush generations

Split the counters:

- `map_generation` changes when the RAM mirror, BIOS mirror, or alias views
  change.
- `code_generation` changes on a guest cache-control flush, reset, or host
  program load.

A mapping change bumps both counters; a pure flush bumps only
`code_generation`. `CachedBlock` stores both and `code_cache_lookup` checks
both, so a block is never reused under a different mapping.

On a pure flush, the JIT may revalidate a compiled block by comparing its stored
instruction words and `map_generation`; if they match, it keeps both the compiled
code and its patched callsites. If the words differ, it discards the code and
recompiles. On a mapping change, it discards all code and clears the slow-PC set,
because an address that used to fault may now be RAM and vice versa.

The slow-PC set is keyed by guest PC and lives in the JIT backend. A recompiled
block consults it and emits the checked path for addresses that have faulted
before, so a flush does not cause a second fault storm.

### D7 - Platform window mechanics

Windows (Win10 1803+):

- reserve 4 GiB with `VirtualAlloc2(MEM_RESERVE | MEM_RESERVE_PLACEHOLDER,
  PAGE_NOACCESS)`;
- split placeholders with `VirtualFree(MEM_RELEASE |
  MEM_PRESERVE_PLACEHOLDER)`;
- back RAM, BIOS, and scratch with a pagefile section
  (`CreateFileMapping(INVALID_HANDLE_VALUE, ...)`) and map views with
  `MapViewOfFile3(MEM_REPLACE_PLACEHOLDER)`;
- use `VirtualProtect` for read-only BIOS and guard pages;
- resolve `VirtualAlloc2` and `MapViewOfFile3` dynamically and fall back when
  they are unavailable.

Linux:

- create a `memfd_create` or `shm_open` backing, size it, copy the BIOS, and map
  `MAP_SHARED` views at `base + guest_off`;
- `MAP_SHARED` is required for alias coherence;
- use `mprotect` for read-only BIOS and guard pages;
- `memfd_create` needs `_GNU_SOURCE` or a `syscall(SYS_memfd_create)` path;
  `shm_open` is the portable fallback.

The 1F80h region is one 64 KiB allocation-granularity region on Windows:
map it RW for scratch, then protect the 4 KiB I/O page as `PAGE_NOACCESS`. The
scratchpad's 3 KiB tail stays accessible at the host page level but the JIT
never uses it; the checked path enforces the 1 KiB range.

### D8 - Scratch, BIOS, fetch, and SMC

- Scratchpad data accesses stay on the checked path. KSEG1 scratch is a guard.
- BIOS is read-only. A BIOS write faults through the window and the checked path
  discards it. If the fault rate ever matters, BIOS writes can stay checked.
- Instruction fetch is not part of JIT blocks; blocks are built only from main
  RAM. Fastmem does not extend fetch to BIOS, scratch, or I/O.
- `FFFE0130h` stays on the checked path. It is rare and already bumps the
  generations and `bus->immediate`.
- SMC is deferred. The first-64-KiB fetch exclusion and the guest flush contract
  remain. The future option is a code-page bitmap checked on stores, which works
  with the virtual window and covers all aliases; MMU-based page protection is
  rejected because the window's aliases are separate VMAs.

## Risks / Trade-offs

- [Signal handler is not async-signal-safe if it does more than patch] -> Patch
  only, use the dual-mapped writable alias, and run the real work in the slow
  stub. Chain non-window faults.
- [W^X or hardened runtime] -> Force asmjit dual mapping; if it is unavailable,
  keep `--fastmem=off` and the checked path.
- [Window or backing leaks across machines] -> `machine_destroy` before
  `arena_destroy`; tests create and destroy many machines; creation failure
  releases partial resources.
- [Windows API availability or host page size] -> Resolve dynamically; require a
  4 KiB host page; otherwise no window.
- [Fault storms on a PC that alternates RAM and I/O] -> Slow-PC set and
  per-callsite patching; measure and accept or refine.
- [Flush-heavy games refault every frame] -> `map_generation` and revalidation
  by block words; a map change still discards code.
- [Address-space pressure from 4 GiB per machine] -> Machines are normally
  one at a time; tests must destroy machines, not only arenas.
- [Dummy regions and scratch tail] -> Guards and the checked path; do not map
  10 MiB of all-ones or expose the scratch tail as RAM.
- [Determinism] -> Guest state and cycles must not change; only host time
  changes. The differential suite runs fastmem on and off.

## Measurement

Recorded on Windows 11 with the MSVC release preset on 2026-11-27, using the
self-contained PeterLemon `ADDU` workload:

```text
psx_bench --path jit --jit on --fastmem on  --cycles 32000000
  jit: 0.273 s  117090234 cycles/s  (500 compiles, 258 patches)
psx_bench --path jit --jit on --fastmem off --cycles 32000000
  jit: 0.262 s  121937139 cycles/s  (500 compiles, 0 patches)
```

The same compile and patch counts appeared at an 8M-cycle budget, so the
callsite patches converge instead of growing with run time. This workload is
instruction-heavy; the window is within measurement noise here. It does not
establish a general speedup, and the rollback stays local: `--fastmem=off`,
`PSX_BUILD_FASTMEM=OFF`, no JIT, `paranoid`, or a host without a usable window
all return to the checked path.

## Migration Plan

1. Fix the phase-3 segment check in `add-r3000-jit` and confirm the software path
   faults on `0x20000000`, `0x40000000`, `0x60000000`, and `0xC0000000`.
2. Add the `GuestWindow` platform layer and `machine_destroy`; switch RAM, BIOS,
   and scratch to shared views with the arena fallback. Verify LUT/window
   coherence without enabling JIT direct access.
3. Add the bus surface (`fastmem_base`, `can_fastmem`, checked access) and its
   tests.
4. JIT: direct accesses, patch slots, metadata, slow stubs; keep `--fastmem=off`
   as the default until the suite is green.
5. Fault handler, patch-and-retry, slow-PC set, generation split; enable
   `--fastmem=on` for tests and measure.
6. Update the handover's measurement task and record the rollback.

Rollback is local: `--fastmem=off`, `PSX_BUILD_FASTMEM=OFF`, or a host without a
window returns the JIT to the phase-3 checked path. The checked LUT path is
never removed.

## Open Questions

- Whether the large EXP1/EXP3 dummies should ever be mapped for speed depends on
  a profile that shows them hot; guards are the correct default.
- Whether the window should be created when the JIT is disabled is deferred; the
  arena path is simpler and is the fallback either way.
- The slow-PC and fault-storm policy is a measurement question; the set is
  correct regardless of the threshold.
