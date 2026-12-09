# Proposal

## Why

A fastmem audit found that the
implementation is architecturally sound but violates several promises the
existing specs already make: the Windows guest window leaks its address
reservation on destruction, debugger writes to RAM do not invalidate cached or
compiled blocks, the PS-EXE sideload copy can fault the host process when the
RAM mirror window is small, JIT spans are never reclaimed on block eviction or
machine destruction, and the safety of the unpatched JIT tiers rests on an
invalidation invariant that nothing enforces at block-chain boundaries. These
are correctness and resource-lifetime defects found at the edges of an
otherwise working design, so they are fixed before they widen.

## What Changes

- **Windows window teardown releases the whole reservation.** Destroy unmaps
  views preserving placeholders, then frees every reserved fragment (coalesce
  or query-walk). The wrong
  `MEM_PRESERVE_PLACEHOLDER` fallback constant (`0x80000` instead of the SDK's
  `0x2`) is corrected.
- **Debugger RAM writes invalidate cached code.** Host writes through the
  debug server bump `code_generation`, mirroring the sideload copy, so blocks
  and JIT code built from pre-write words are revalidated or discarded.
- **Sideload cannot fault the host.** The PS-EXE copy validates the load range
  against the active RAM mirror window in window mode and reports failure
  instead of copying into guard pages.
- **JIT spans are reclaimed.** Block-slot eviction retires the evicted span at
  a safe point between runs, and destroying a machine/JIT releases its spans
  from the process-wide allocator instead of orphaning them.
- **Stale-immediate invariant is enforced, not assumed.** Block chaining
  validates the bus mapping generation before entering a successor compiled
  under baked mirror/BIOS immediates, so a mapping change can never execute
  stale direct accesses.
- **Mirror-write pinning.** RAM mirror sizes are multiples of the 1 MiB window
  granularity the LUT and protections both assume; rewriting the same
  DRAM_CTRL/DEV2 value does not rebuild pages or discard compiled code, and a
  BIOS-cycle change no longer bumps `map_generation`.

Out of scope: enlarging the reservation with guard pages around the 4 GiB
view (tracked as a follow-up hardening option, see design.md), mid-block
resume trampolines for patched faults, any change to the guest flush/SMC
contract (DMA-loaded code still relies on the guest FlushCache write,
ps1_docs/kernelbios/file-execute-and-flush-cache.md), a macOS fault handler,
and executing guest code from the window.

## Capabilities

### New Capabilities

<!-- None. This change brings the implementation back in line with existing
     spec promises and pins internal invariants; it introduces no new durable
     behavior area. -->

### Modified Capabilities

- `platform/guest-window`: the lifetime requirement's no-leak guarantee is made
  testable on Windows — repeated create/destroy cycles release the full
  reservation, not just the views.
- `emulator/sideload`: a PS-EXE load whose range extends beyond the active RAM
  mirror window is rejected without terminating the host process.
- `emulator/block-execution`: host-side writes from the debugger invalidate
  cached blocks like other host program loads (ps1_docs/kernelbios/file-execute-and-flush-cache.md).
- `emulator/jit-execution`: debugger-written code is not executed from stale
  compiled blocks, chained successors are generation-checked before entry,
  and compiled spans are reclaimed so long runs with evictions do not
  permanently exhaust JIT compilation.

## Impact

- Affected code: `src/core/win32_base.cpp` (window destroy, placeholder
  constant), `src/core/guest_window.h` (only if the fragment walk needs it),
  `src/emulator/machine.cpp` (window mapping unchanged), `src/emulator/bus.cpp`
  (mirror-size contract, same-value write dedup, `bios_cycles` generation),
  `src/emulator/sideload.cpp` (mirror validation), `src/emulator/jit_x64.cpp`
  and `src/emulator/block_cache.cpp` (span retirement/reclaim, chain
  generation check), `src/emulator/cpu.cpp` (safe-point span release),
  `src/platform/debug_server.cpp` (generation bump on RAM writes),
  `src/platform/launch.cpp` (flush JIT spans on teardown if needed).
- Guest-visible behavior: none for correctly running software. Two observable
  changes only where current behavior is a host crash or stale execution:
  debugger-patched code now takes effect after detach, and an out-of-mirror
  PS-EXE load now reports failure instead of terminating the process
  (window mode only; arena-fallback mode already accepted the full 2 MiB).
- No new dependencies; no build-config changes. Windows teardown uses APIs
  already loaded dynamically (`UnmapViewOfFileEx`) plus `VirtualQuery`.
- Hardware references: `ps1_docs/system/memorymap.md`,
  `ps1_docs/system/memorycontrol.md` (DRAM_CTRL mirror window, DEV2),
  `ps1_docs/kernelbios/file-execute-and-flush-cache.md` (flush contract).
