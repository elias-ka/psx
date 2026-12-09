# Proposal

## Why

The block cache allocates 16,384 `CachedBlock`s at 640 B each (10 MiB committed in the machine arena), mostly padding around `CachedOp`'s ten byte fields, and the JIT span/site registries are similarly padded. Packing these structs needs a portable, deterministic bitfield primitive — hand-rolled shift/mask constants per struct are error-prone and don't reuse. A small reusable `BitField` view type lets packed structs keep named field access while shrinking `CachedBlock` to 448 B (~3 MiB less committed memory, which becomes resident as slots are used).

## What Changes

- Add `src/core/bit_field.h`: an original, minimal `BitField<position, bits, T, StorageType>` view class with shift/mask semantics defined by this project (no implementation-defined layout, no exceptions/RTTI). Implicit conversion to `T` and assignment from `T` preserve existing field syntax; copy-assignment is deleted so a field-to-field assignment cannot silently copy the whole storage word. Signed value types sign-extend; enum value types use a separate storage type.
- Restructure `CachedOp` (`src/emulator/block_cache.h`) into `aux` plus two packed `u32` words viewed through `BitField`: `id` (7 bits), `rs`/`rt`/`rd`/`sa` (5 each), `funct`/`writes_reg`/`flags`/`fetch_cycles` (6 each), `load_mode` (2). Field positions mirror the instruction encoding in `ps1_docs/cpu/cpuspecifications.md`. The `reads` register mask is removed from the struct and computed on demand by the JIT compiler from the existing `op_reads_reg` helper (its only consumer is JIT liveness, at compile time).
- Pack the JIT registry structs (`src/emulator/jit_x64.cpp`): `JitCallsite` small fields (`width`, `sign`, `is_write`, `dst`, `load_mode`) into one viewed word (24 B → 20 B), and `JitSpan` (`size` narrows to `u32`; `site_start`/`site_count`/`retired` pack into one word) (40 B → 24 B), with compile-time rejection when a span would exceed the packed ranges (falls back to the interpreter for that block, as today's capacity check does).
- Add `static_assert`s on the packed sizes (`CachedOp` 12 B, `CachedBlock` 448 B, `JitCallsite` 20 B, `JitSpan` 24 B) and unit tests for `BitField` in the foundation test target.
- Replace whole-struct assignments of packed types with `mem_copy`/`mem_zero` at the audited sites (block builder, JIT site init and span compaction), since packed structs are not copy-assignable.
- No behavior change is intended: decoded instruction semantics, block execution, JIT compilation, and fallback paths are unchanged.

Explicitly out of scope (separate follow-up change): applying `BitField` to device registers (GPU status/tpage/tex-window/display mode, DMA CHCR, SPU control/ADSR, GTE command/flag/color, CD-ROM mode/stat, timers, SIO, MDEC control). Also out of scope here: replacing `decode_fields` with an instruction-word view, COP0 SR/CAUSE views, rasterizer texel/color field views in inner loops, changing the block-cache entry count, and other arena allocation changes (frontend buffers, MDEC buffers, BIOS loading, bus page tables).

## Capabilities

### New Capabilities
- `core/bit-field`: portable bitfield view semantics — field extraction/insertion over a storage word, signed sign-extension, enum-backed fields, field isolation, and deleted copy-assignment.

### Modified Capabilities
- None. Block-cache and JIT behavior requirements are unchanged; only their internal representation changes.

## Impact

- Affected subsystems: `src/core/` (new header + foundation tests), `src/emulator/block_cache.h/.cpp`, `src/emulator/cpu.cpp` (field reads only), `src/emulator/jit_x64.cpp`.
- No new dependencies; no exceptions or RTTI introduced.
- Committed memory: block-cache allocation drops ~3 MiB (10 MiB → 7 MiB at 16,384 entries); JIT registry caps drop ~1 MiB combined. Working-set reduction tracks touched pages and is realized fully for the block cache as slots are built.
- Validation: existing CPU/GPU/SPU ROM suites and the PeterLemon manifest must pass unchanged; a bench spot-check (interpreter and JIT) confirms field extraction costs nothing measurable in the default JIT mode.
