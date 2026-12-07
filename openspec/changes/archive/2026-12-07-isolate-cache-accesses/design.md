# Design

## Context

See `proposal.md` for motivation. The behavior comes from
`ps1_docs/system/memorycontrol.md` ("FFFE0130h - BCC") and the new isolated
cache text in `ps1_docs/cpu/cpuspecifications.md`.

Today `store_bus` returns early when `SR_ISC` is set, so stores never reach
memory but nothing models the cache. `load_bus` has no isolation check, so an
isolated load reads RAM, the scratchpad, or a device and can fault. The JIT
helps by skipping direct stores under isolation (`emit_isc_skip`) but still
emits direct loads.

## Goals / Non-Goals

**Goals:**

- Isolated loads and stores are self-contained: no bus access, no fault.
- `BCC` selects code-word or tag storage; `IS1` clear addresses nothing.
- Tag and code-word reads match the documented layout.
- Interpreter, block runner, and JIT all take the same path.

**Non-Goals:**

- Cache refill, valid-bit aging, IBLKSZ, and scratchpad-as-data-cache.
- The console-specific isolated-load AND quirk and the `RAM=1, DS=0` hang.

## Decisions

- **Storage lives in `Cpu`.** The cache is CPU state and the reset path already
  clears CPU registers. Two fixed arrays are enough: `icache_code[1024]` indexed
  by `(addr >> 2) & 0x3FF`, and `icache_tag[256]` indexed by
  `(addr >> 4) & 0xFF`. 4 KiB + 1 KiB is negligible next to the GTE and RAM.
- **Decode BCC directly.** `IS1` is bit 11 and `TAG` is bit 2. The table in the
  docs also varies `RAM` and `DS`, but those only change which consoles use the
  scratchpad as a data cache, which is not modeled.
- **Tag value is `(value & 0xF) | (addr & 0xFFFFF000)`.** A tag read returns
  `(tag & 0xF)` plus bit 4 when `(tag & 0xFFFFF000) == (addr & 0xFFFFF000)`.
- **Width handling is shared with normal loads.** The model returns a word; the
  existing template extracts the addressed byte/halfword and sign-extends it.
  Stores write the whole incoming register value, matching the documented
  "halfword and byte stores write the whole register".
- **JIT routes isolated accesses to the checked helper.** A test of `SR_ISC`
  before each direct load/store jumps to the existing slow path, which calls
  `cpu_jit_load` / `cpu_jit_store`. The constant-address fast path falls through
  to the general path when isolation is set. `emit_isc_skip` is removed.
- **Cycle cost.** Isolated accesses consume the one-cycle issue like a cached
  access; the normal region data cost is skipped.

## Risks / Trade-offs

- Early consoles mask the low halfword of an isolated `0001E988h` load with the
  scratchpad. The emulator returns the plain code word; no known guest reads it
  back, and the model has no console-model input.
- `RAM=1, DS=0` is left as working scratchpad instead of hanging the guest. A
  high-level emulator should not reproduce a fault that only broken settings
  trigger.
