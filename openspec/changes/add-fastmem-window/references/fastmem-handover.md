# Handover: Phase 3.5 — Hardware fastmem for the tiered R3000 JIT

This is the phase-3.5 section for `openspec/changes/add-r3000-jit/`. It assumes the
JIT design's decisions: `CachedBlock` is the IR, the interpreter stays tier 0, the
JIT uses asmjit `Assembler` + `JitRuntime` (no `Compiler`), `rbx = Cpu*`,
`rbp = Bus*`, `r12 = bus->ram`, `r13 = local cycles_total`, and guest GPRs live in
`Cpu.gpr[]` in memory. It fits after phase 3 (inline RAM load/store fast paths)
and before phase 4 (hot-block tier + chaining). Phase 4 and 5 are orthogonal.

## Why phase 3.5 exists

The phase-3 `lw` sequence is already software fastmem in generated code:

```asm
mov eax, [rbx + GPR + rs*4]
add eax, imm
mov edx, eax
and edx, 0x1FFFFFFF          ; physical
cmp edx, ram_mirror_size     ; baked mapping window
jae slow_path
and edx, BUS_RAM_SIZE-1      ; 2 MiB mirror
mov edx, [r12 + rdx]         ; r12 = bus->ram
mov [rbx + GPR + rt*4], edx
add r13d, 6
```

Hardware fastmem replaces the middle with a direct host access through a 4 GiB
guest window:

```asm
mov eax, [rbx + GPR + rs*4]
add eax, imm
mov edx, [r12 + rax]         ; r12 = fastmem_base
mov [rbx + GPR + rt*4], edx
add r13d, 6
```

That removes `mov edx,eax`, `and`, `cmp`, `jae`, and the second `and` — four or
five instructions and a branch per RAM access. The measured isolated cost of the
LUT lookup in the interpreter was ~0.4 ns/read; in JIT code the same shape is a
larger fraction of the access, but still a single-digit percent of frame time,
not the article's 2.4x. Phase 3.5 is a measured optimization, not a prerequisite
for the JIT.

## Required phase-3 fix (do this regardless)

The phase-3 `and 0x1FFFFFFF` check accepts addresses the bus must reject:

- `lui $t0, 0x2000; lw ...` -> `0x20000000 & 0x1FFFFFFF = 0`, passes
  `edx < ram_mirror_size`, and reads RAM[0]. Hardware faults: KUSEG above
  512 MiB is invalid (`ps1_docs/system/memorymap.md`).
- `lui $t0, 0xC000; lw ...` -> `0xC0000000 & 0x1FFFFFFF = 0`, reads RAM[0].
  Hardware faults: KSEG2 is cache control/unmapped; only `FFFE0130h` is special.

The interpreter's virtual LUT has null entries there and takes `bus->fault`
(`src/emulator/bus.cpp:233`, `src/emulator/bus.cpp:261`). Fix before phase 3
ships, either:

1. Add a segment check before the RAM check: reject
   `0x20000000..0x7FFFFFFF` and `>= 0xC0000000`; or
2. Land the virtual fastmem window first; the access faults and patches to slow.

The differential test must cover `0x20000000`, `0x40000000`, `0x60000000`, and
`0xC0000000`, not just valid RAM aliases.

## Decision D1 — Virtual 4 GiB window, not a physical 512 MiB window

Use a per-machine 4 GiB virtual reservation, host address `base + guest_va`:

```
0x00000000  RAM 2 MiB x4 (DRAM_CTRL mirror window)      RW
0x00800000  guard (window shrinks/grows with DRAM_CTRL)
0x1F000000  EXP1 dummy                                   RO all-ones (or guard)
0x1F800000  scratch 1 KiB (4 KiB host page)              RW, checked path (see D7)
0x1F801000  I/O 4 KiB                                    guard -> fault -> device
0x1F802000  DEV8 dummy                                   RO all-ones
0x1FA00000  EXP3 dummy                                   RO all-ones
0x1FC00000  BIOS 512 KiB x8 (DEV2 mirror)                RO
0x20000000  KUSEG hole                                   guard -> bus error
0x80000000  RAM/BIOS views (KSEG0)                       same pages
0xA0000000  RAM/BIOS views (KSEG1)                       same pages, no scratch
0xC0000000  KSEG2                                        guard (except FFFE0130)
```

Why virtual:

- KUSEG hole, KSEG2, KSEG1 scratch exclusion, and the cache-control page all fall
  out of the map; no per-access segment compares.
- Host address = guest VA, so the JIT uses the address register unchanged and
  the fault handler recovers the exact guest address with `fault - base`.
- The phase-3 KUSEG/KSEG2 gap above disappears.

Costs/limits:

- RAM and BIOS aliases are separate views/VMAs, so an `mprotect`/`VirtualProtect`
  on one view does not cover the others. Do not base SMC on page protection in
  this change; see D8.
- Host page size must be <= 4 KiB for the map to be exact. If
  `os_page_size() > 4096`, `bus_fastmem_base` is null and the JIT keeps the
  phase-3 software fast path. (DuckStation switches to its LUT mode on 16 KiB
  hosts for the same reason.)

## Decision D2 — Bus surface

Keep the existing LUT and `bus_read*`/`bus_write*` unchanged. They remain the
interpreter path, the debug-server path, the slow-stub path, and the no-window
fallback. Add:

```c
// Null when no window exists for this machine; the JIT then uses bus->ram.
u8*  bus_fastmem_base(Bus const* bus);

// True when a direct window access is safe for this virtual address.
// RAM: yes, any segment/width. BIOS: reads only. Scratch: data reads,
// not KSEG1, not fetch. I/O, KSEG2, KUSEG hole, unmapped: no.
bool bus_can_fastmem(Bus const* bus, u32 addr, u32 width, bool write);

// Checked access for slow stubs. Never touches the window; uses the
// existing LUT/region path and sets bus->fault as today.
u32  bus_read_checked(Bus* bus, u32 addr, u32 width);
void bus_write_checked(Bus* bus, u32 addr, u32 value, u32 width);
```

`Bus` owns the window (`GuestWindow* window; u8* fastmem_base;`). Create it in
`bus_init`, release it in a new `bus_destroy` called by `machine_destroy` before
`arena_destroy`. Machines created per test must not leak views/handles.

## Decision D3 — Remap and generations

`bus_rebuild_pages` already runs on `DRAM_CTRL` (`1F801060h`), DEV2 Delay/Size
(`1F801010h`), reset, and host load, and bumps `code_generation`. Extend it to
rebuild the window views. Separate the two notions:

- `map_generation` changes when views/aliases/mirror sizes change.
- `code_generation` changes on a guest flush (`FFFE0130h`), reset, or host load.

A pure flush may revalidate a `CachedBlock` by comparing its `words`; if the
words and `map_generation` are unchanged, keep the compiled code **and its
patched fastmem callsites**. A map change must flush and clear the slow-PC set.
Without this split, a game that flushes every frame would refault every MMIO
callsite every frame.

## Decision D4 — JIT ABI and emission

- `r12` becomes `fastmem_base` when non-null; otherwise keep `bus->ram` and the
  phase-3 software path. Slow helpers take `Bus*` from `rbp`, so generated code
  does not need `bus->ram` when the window is active. If a later register cache
  wants both, add `r14`; there is no allocator to fight.
- Constant addresses: call `bus_can_fastmem` at compile time; emit the direct
  access or the existing slow call.
- Dynamic addresses: emit the direct access plus a fixed-size, NOP-padded patch
  slot (16 bytes is enough for `mov rax, imm64; call rax`). Record
  `{host_pc, guest_pc, width, sign, is_write, dst, src, load_mode,
  continuation}` in a per-block metadata table.
- A fast RAM access adds the same +6 cycles as phase 3. The slow stub calls the
  checked access, which adds the real `bus_data_cycles` cost. Flush/merge `r13`
  around the cold call; do not double-count.
- Load delay follows phase-3 specialization: the stub commits according to
  `BLOCK_LOAD_IMMEDIATE`, `BLOCK_LOAD_DELAYED`, or `BLOCK_LOAD_CANCEL`; mirror
  `pending_load` in v1.
- Device stores: the slow stub sets `bus->immediate`; the block exits as today.
- `LWL`/`LWR` and alignment exceptions are unchanged; the fastmem access is the
  aligned word access the existing lowering already uses.

## Decision D5 — Fault handler and patch-and-retry

Install one process-wide handler (Windows VEH; Linux `sigaction(SIGSEGV)` with
`SA_SIGINFO`). It must check, in order:

1. Fault address is inside this machine's window.
2. The faulting thread is the emulation thread (thread-local `Machine*`/JIT
   state; the SDL frontend runs the machine on a worker thread).
3. The host PC is in a recorded fastmem callsite range.
4. No nested handler is active.

Then look up the callsite metadata, patch the slot to a call/jump to the slow
stub, mark the guest PC as previously faulted, and resume at the same
instruction (`CONTINUE_EXECUTION` / return from the signal handler). The
patched instruction re-executes and calls the slow stub; no register recovery is
needed. This is DuckStation's `HandleFastmemException`/`BackpatchLoadStore`
model, not the article's Capstone/backtrace approach.

The slow stub:

- calls `bus_read_checked`/`bus_write_checked`;
- commits the value according to `load_mode`;
- checks `bus->fault` (raise the guest exception / jump to epilogue) and
  `bus->immediate` (exit the block after the store);
- otherwise jumps back to the recorded continuation.

For non-window faults, chain to the previous handler (ASan/TSan handlers on
Linux; other VEH handlers on Windows). Do not call non-async-signal-safe code
from the Linux handler beyond the patch itself; the slow stub runs in normal
context after the patch.

## Decision D6 — Platform window

Windows (Win10 1803+):

- `VirtualAlloc2(NULL, NULL, 4 GiB, MEM_RESERVE | MEM_RESERVE_PLACEHOLDER,
  PAGE_NOACCESS, NULL, 0)`.
- Split placeholders with `VirtualFree(..., MEM_RELEASE |
  MEM_PRESERVE_PLACEHOLDER)`.
- Back RAM/BIOS/scratch with pagefile sections
  (`CreateFileMapping(INVALID_HANDLE_VALUE, ...)`), and map views with
  `MapViewOfFile3(..., MEM_REPLACE_PLACEHOLDER, ...)`.
- `VirtualProtect` for RO BIOS and 4 KiB guard pages inside the 64 KiB
  allocation-granularity regions (scratch + I/O share the `1F80h` 64 KiB
  region; protect the I/O 4 KiB page as `PAGE_NOACCESS`).
- Resolve `VirtualAlloc2`/`MapViewOfFile3` dynamically so an older host falls
  back to `bus_fastmem_base == null`.

Linux:

- `memfd_create("psx-ram", MFD_CLOEXEC)` + `ftruncate` for RAM/BIOS; copy BIOS,
  then map RO views.
- `mmap(base + guest_off, size, PROT_READ|PROT_WRITE, MAP_SHARED|MAP_FIXED, fd,
  file_off)`; `MAP_SHARED` is required for alias coherence. `mprotect` for RO
  and guard pages.
- `mmap` offsets are page-aligned; the RAM mirror uses file offset 0 repeatedly.

Both: 4 GiB reservation per machine (two machines in the tests coexist; 8 GiB VA
is fine on x64). If creation fails at any step, unmap what was mapped, release
the reservation, set `fastmem_base = null`, and keep the LUT path.

## Decision D7 — Scratchpad, BIOS, and fetch

- Scratchpad is 1 KiB inside a 4 KiB host page. Page-granular protection cannot
  map the valid 1 KiB and fault the next 3 KiB. Keep scratch on the checked path
  (default), or add a JIT-specific 1 KiB range check + direct pointer. Do not map
  the page and silently read the tail; the bus spec requires a fault there.
- BIOS is mapped read-only. Reads can be fastmem; writes fault and the slow
  write discards, matching `bus_write`'s discard page. If that fault rate ever
  matters, keep BIOS writes on the checked path.
- Instruction fetch is not part of JIT blocks (blocks are built only from main
  RAM). Fastmem's fetch benefit is limited to block building, which is cold.
  Do not extend the JIT to BIOS/scratch/I/O fetch in this change.
- `FFFE0130h` (KSEG2 cache control) stays on the checked path; it is rare and
  already bumps `code_generation`/`immediate`.

## Decision D8 — SMC deferred

Do not add MMU-based SMC page protection in phase 3.5. Keep the first-64-KiB
exclusion (`bus_fetch_is_ram`) and the FlushCache contract. The virtual window's
separate alias views make `mprotect`-based SMC awkward; the future option is a
code-page bitmap checked on stores (the JIT knows the physical address), which
works with the virtual window and covers all aliases. That is a separate change.

## Tasks for `tasks.md`

- [ ] 3.5.1 Add `bus_fastmem_base`, `bus_can_fastmem`,
  `bus_read_checked`/`bus_write_checked`; null-window fallback.
- [ ] 3.5.2 Add the per-machine `GuestWindow` (Windows placeholders/
  `MapViewOfFile3`; Linux `memfd`/`mmap`); 4 GiB layout with RAM/BIOS/scratch,
  RO BIOS, guards; host-page-size check.
- [ ] 3.5.3 Wire window creation to `bus_init` and release to `bus_destroy`
  before `arena_destroy`; keep the LUT and `bus_read*` unchanged.
- [ ] 3.5.4 Remap views from `bus_rebuild_pages`; add `map_generation` and the
  revalidation-by-`words` path across pure flushes.
- [ ] 3.5.5 JIT: `r12 = fastmem_base`; direct RAM loads/stores; fixed patch
  slots and callsite metadata.
- [ ] 3.5.6 Fault handler (VEH/`sigaction`), window/thread/host-PC checks,
  patch-and-retry, slow-PC marks; slow stubs with `fault`/`immediate` checks.
- [ ] 3.5.7 `--fastmem=off`, no-window fallback, `PSX_BUILD_JIT` gating.
- [ ] 3.5.8 Verification: KUSEG hole/KSEG2; MMIO first-fault patch; BIOS write
  discard; scratch and KSEG1 scratch; bus errors; load delay/cycles; differential
  JIT vs `cpu_run_block` vs `cpu_step` with fastmem on/off.
- [ ] 3.5.9 Measure `psx_bench` JIT fastmem on/off; count faults/patches per
  frame and confirm convergence; SOTN title screen.
- [ ] 3.5.10 Record the rollback (`--fastmem=off` and no-window hosts) and the
  rejected alternative (physical 512 MiB window / MMU SMC) in `design.md`.

## Spec delta for `emulator/block-execution`

Add requirements:

1. **JIT fastmem equivalence** — a fastmem access returns/stores the same value
   and consumes the same cycles as the checked path for RAM (and ROM reads).
2. **Fault recovery preserves the guest access** — an MMIO/unmapped/scratch/
   KSEG1/ROM-write fault patches host code, resumes at the same guest
   instruction, and neither skips nor duplicates it.
3. **Fallback** — with `--fastmem=off` or no window, the JIT uses the phase-3
   checked path and all suites pass.
4. **Mapping vs flush generations** — a pure guest flush may reuse compiled code
   when the words and mapping are unchanged; a mapping change invalidates code
   and clears slow-PC marks.
5. **Observation and device boundaries** — fastmem stores to MMIO still set
   `bus->immediate` and exit the block; watch PCs, IRQ checks, and deadline
   checks are unchanged.

Optional `platform/memory` delta: executable allocation/W^X and the guest-window
reserve/map/protect/release API, if the platform surface should be specified
rather than left as an implementation detail.

## Validation

- Bus window vs LUT self-test for RAM aliases, DRAM_CTRL windows, BIOS mirror,
  scratch, guards, and bus errors.
- KUSEG hole (`0x20000000`, `0x40000000`, `0x60000000`) and KSEG2 (`0xC0000000`)
  must fault in both the software fast path and the fastmem path.
- MMIO load: first execution faults once, patches, subsequent executions take
  the slow stub, value/cycles match the interpreter.
- BIOS write is discarded; scratch data reads work; KSEG1 scratch and scratch
  fetch fault; unmapped loads raise DBE.
- Differential: JIT fastmem on/off vs `cpu_run_block` vs `cpu_step` for full
  `Cpu` state (GPR/COP0/HI/LO/pending loads/cycles).
- PeterLemon, JaCzekanski, GPU goldens, SPU, SOTN field-6000 pixel tags;
  `psx_bench` throughput; sanitizer preset with fastmem off.

## Risks

- Linux signal context: the handler is technically async-signal-unsafe if it
  does more than patch; keep emulator work in the slow stub, and chain to the
  previous handler for non-window faults.
- ASan/UBSan handler chaining; run sanitizers with `--fastmem=off` if needed.
- W^X code buffers: confirm asmjit's allocator protection; toggle before
  patching if needed. x64 I-cache is coherent; ARM64 would need
  `__builtin___clear_cache`.
- Lifetime: per-machine window, `machine_destroy`, JIT metadata cleanup on code
  arena retirement; never free executing code.
- Multi-thread/multi-machine: thread-local handler state; per-machine base and
  metadata; the SDL worker thread is the only one that faults.
- Windows API availability (Win10 1803+) and host page size >4 KiB: fall back
  to the LUT/software path.
- Fault storms: a guest PC that alternates RAM/MMIO becomes permanently slow
  after the first fault; measure and accept or refine.
- Flush-heavy games: the `map_generation` split and revalidation-by-`words` are
  the mitigation; otherwise patches/refaults repeat every frame.
- Determinism: guest cycles and state must not change; only host time changes.
