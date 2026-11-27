# Proposal

## Why

The JIT's software fast path still spends a segment and range check plus a branch
on every RAM access. A per-machine 4 GiB virtual window that maps guest virtual
addresses to host virtual addresses lets generated code use one direct host
access and removes the software segment check that the phase-3 path needs to
reject the KUSEG hole and KSEG2. It is a measured optimization, not a
prerequisite: the JIT ships and passes its suites without it.

## What Changes

- Add a per-machine 4 GiB guest window with RAM (the RAM mirror window), BIOS
  (the DEV2 mirror), scratch, and guard pages. Guest VA is the host offset, so a
  JIT access is `[fastmem_base + guest_va]` and a fault address is
  `fault - fastmem_base`.
- Make RAM, BIOS, and scratch views of a shared section or memfd so the existing
  LUT and the window address the same physical bytes. Add a machine/window
  destroy path; the window is an OS resource, not arena memory.
- Add `bus_fastmem_base`, `bus_can_fastmem`, `bus_read_checked`, and
  `bus_write_checked`. The LUT and `bus_read*`/`bus_write*` stay as the
  interpreter, debug, slow-stub, and no-window path.
- JIT: use `fastmem_base` in `r12`, emit direct accesses with a fixed patch slot,
  and record per-callsite metadata (guest PC, width, sign, write, destination or
  source register, load mode, continuation).
- Install one process-wide fault handler (Windows VEH; Linux `sigaction`) that
  checks the window, thread, and host PC, patches the callsite to a slow stub,
  and resumes the same guest instruction. The slow stub performs the checked
  access, handles `bus->fault` and `bus->immediate`, and continues.
- Split `map_generation` from `code_generation`: a pure guest flush may reuse
  compiled code and patches when the block words and mapping are unchanged; a
  mapping change invalidates code and clears patch marks.
- Keep scratch, BIOS writes, and `FFFE0130h` on the checked path. Do not add SMC
  page protection or JIT fetch from BIOS, scratch, or I/O.
- Fallbacks: `--fastmem=off`, no window (host page size greater than 4 KiB, older
  Windows, allocation failure), no JIT, and `paranoid` mode.
- Requires `add-r3000-jit` phase 3 (the software RAM fast path plus the segment
  check). Out of scope: SMC, ARM64, multi-threaded machines, and changing the
  interpreter's memory map.

## Capabilities

### New Capabilities

- `platform/guest-window`: the 4 GiB guest-address window API, layout,
  protection, lifetime, and fallback.

### Modified Capabilities

- `emulator/block-execution`: fastmem access equivalence, fault recovery,
  mapping-versus-flush generations, and observation and device boundaries.

## Impact

- Affected code: `src/emulator/bus.*`, `machine.*`, `block_cache.*`, `cpu.cpp`,
  `src/core/win32_base.cpp`, `src/core/posix_base.cpp`, `src/CMakeLists.txt`,
  and the JIT backend.
- New `GuestWindow` and platform mapping surface; `Bus` owns the window and
  `fastmem_base`. Add `machine_destroy` (or an arena destructor hook) and update
  the session, benchmark, and test runners.
- OS dependencies: Windows `VirtualAlloc2` and `MapViewOfFile3` (Win10 1803+,
  resolved dynamically); Linux `memfd_create` and `mmap(MAP_SHARED)` with a
  POSIX `shm_open` fallback; VEH and `sigaction` handlers.
- Memory: 4 GiB reserved VA per machine, committed only for the roughly 2.5 MiB
  of RAM, BIOS, and scratch plus the separate JIT code arena; no new arena
  allocation for the guest buffers.
- Hardware reference: `ps1_docs/system/memorymap.md` (KUSEG, KSEG0, KSEG1,
  KSEG2, RAM, BIOS, scratch ranges), `ps1_docs/system/memorycontrol.md`
  (`DRAM_CTRL`), and
  `ps1_docs/kernelbios/file-execute-and-flush-cache.md` (flush).
- Validation: KUSEG hole, KSEG2, scratch, and BIOS behavior; first-fault
  patch-and-retry; differential JIT versus interpreter; PeterLemon, JaCzekanski,
  GPU, and SPU suites; SOTN field-6000 pixel tags; fastmem on/off throughput.
