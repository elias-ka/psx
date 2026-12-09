# Design

## Context

`CachedOp` (src/emulator/block_cache.h) stores two `u32` words plus ten `u8` fields (20 B after padding); `CachedBlock` wraps 24 of them plus a 96 B `words` array and JIT bookkeeping pointers (640 B). The block array is one `push_array` in the machine's persistent arena, so committed memory scales linearly with the entry size. The JIT registry structs in src/emulator/jit_x64.cpp have the same shape problem at smaller scale. No unions exist in the codebase today, and the arena `push_*` helpers require implicit-lifetime types. See proposal.md for motivation.

## Goals / Non-Goals

**Goals:**

- One small portable bitfield view type in `src/core/bit_field.h`, used to pack `CachedOp`, `JitCallsite`, and `JitSpan` with named field access intact.
- Behavior-identical layouts: same decoded values, same cycle accounting, same JIT fallback behavior.
- Compile-time size guarantees (`static_assert`) so packaging regressions fail the build.

**Non-Goals:**

- Device-register adoption (GPU/DMA/SPU/GTE/CD-ROM/timers/SIO/MDEC) — separate follow-up change.
- Instruction-word views replacing `decode_fields`, COP0 views, rasterizer texel views.
- Changing `BLOCK_CACHE_BLOCKS`, arena reserve/commit policy, or any other allocation.

## Decisions

### BitField API and semantics

`BitField<position, bits, T, StorageType>` where `position` counts bits from the least-significant bit of the storage word, `bits` is the field width, `T` is the value type (unsigned integral, signed integral, or enum class), and `StorageType` defaults to `T`'s underlying type for enums and `T` otherwise. The class is a storage-word view meant to sit in a union beside the raw word.

- Implicit conversion `operator T()` and assignment `operator=(T)` (masked read-modify-write) keep existing field syntax (`op->rs = f.rs`) working at current call sites. Compound assignment (`|=`, `&=`) inserts the combined field value, covering the accumulated-flags pattern in the block builder without rewriting those sites.
- Copy-assignment is deleted. The defaulted alternative would copy the entire storage word on field-to-field assignment and silently clobber neighbouring fields; deletion turns that class of bug into a compile error. Copy construction remains defaulted (whole-word snapshot semantics for by-value reads).
- `value()` is provided for contexts that need an explicit `T` (logging/formatting, where implicit conversion does not participate).
- Signed `T` extracts via cast to `s32`, shift left by `(32 - position - bits)`, arithmetic shift right by `(32 - bits)` (with the full-width case handled without overshift); insertion masks to the field width. Unsigned masks are computed in `u64` to avoid overflow at `bits == 32`.
- `static_assert`s reject `bits == 0`, `position + bits` beyond the storage width, and value types that are not trivially copyable integral/enum types. One-bit boolean meanings use `u32` fields, not `bool` value types.
- Implementation is original and header-only, ~50 lines, no exceptions/RTTI, no `#pragma pack`. It lives in its own `src/core/bit_field.h` rather than `base.h` so only packed-struct headers include it. One template family is added deliberately: the primitive is reused by every packed struct in this change and by the planned register follow-up, and it compiles to the same shift/mask sequences as manual packing.

Alternatives considered: language bitfields (implementation-defined allocation order/straddling across MSVC and GCC, rejected as non-portable); per-struct named shift constants with free accessor functions (portable, but boilerplate per struct and churn at ~150 field-access sites in the touched files); explicit `Value()`/`Assign()` only (safe, but the same churn for no additional safety once copy-assignment is deleted).

### CachedOp layout

Two viewed `u32` words after `aux` (12 B total; `CachedBlock` becomes 448 B):

| Word | Fields (position:width) |
|---|---|
| lo | `id` 0:7, `rs` 7:5, `rt` 12:5, `rd` 17:5, `sa` 22:5 |
| hi | `funct` 0:6, `writes_reg` 6:6, `flags` 12:6, `fetch_cycles` 18:6, `load_mode` 24:2 |

Width justification: `BlockOp` has 70 values (7 bits); register fields are 5 bits; `writes_reg` ranges 0–32 (6 bits); `flags` uses 6 defined bits; `fetch_cycles` values are 1/5/7/27/33 (6 bits); `load_mode` has 3 values (2 bits). `id` is enum-backed (`BlockOp` over `u32` storage); all other fields are `u32`-valued. The raw words are the first members of each union so value-initialization (`CachedOp{}` in the builder) zeroes the packed words before field assignment.

The `reads` mask is removed. Its only consumer is JIT liveness, which runs at compile time; the compiler will compute the mask per op with the existing `op_reads_reg` helper instead of reading a stored field. The builder's load-delay pass already uses that helper and is unchanged.

### JIT registry layouts

- `JitCallsite` (24 B → 20 B): the four `u32` offsets stay; `width` (3 bits; values 1/2/4), `sign` (1), `is_write` (1), `dst` (5), and `load_mode` (2) pack into one viewed word.
- `JitSpan` (40 B → 24 B): `rx`/`rw` stay pointers; `size` narrows `iz` → `u32` (code spans are far below 4 GiB; the compile path rejects spans whose `code_size` exceeds `u32` by returning null, i.e. interpreter fallback, mirroring the existing capacity rejection); `site_start` (18 bits, covers 0–131072), `site_count` (13 bits), and `retired` (1 bit) pack into one viewed word, with the same reject-on-overflow guard for `emit.count`.

### Copy-assignment audit

Packed structs are not copy-assignable. Sites that assign them whole become `mem_copy`/`mem_zero` (the codebase's byte-copy helpers), which preserves the exact same bytes:

- Block builder: `block->ops[n] = op` and `= slot` (src/emulator/block_cache.cpp) → `mem_copy`.
- JIT compile: `site = {}` (src/emulator/jit_x64.cpp) → `mem_zero` the site, then field assignments as today.
- JIT reclaim: `JitSpan span = jit->spans[i]` is copy-construction (kept); `jit->spans[out_span++] = span` → `mem_copy`.

### Lifetime and memory source

Nothing new is allocated. `CachedBlock` remains the machine persistent arena's `push_array`; the JIT context remains in the launch persistent arena. packed structs are only ever byte-initialized (arena zeroing/`mem_zero`) and then written field-by-field or copied as bytes — never relied on for assignment semantics. A first-task spike verifies on both build presets that `push_array<CachedBlock>` and the union views compile and behave under the arena lifetime helpers, and records which trait `static_assert`s hold; if the implicit-conversion API proves incompatible with arena lifetime on either compiler, the fallback is switching the class to explicit `value()`/`assign()` before any packed struct lands (layout unchanged, call-site syntax only). Spike result (MSVC 14.52, `/std:c++23`): the deleted-copy-assignment form with no declared move operations is trivially copyable and standard-layout, `std::start_lifetime_as_array` accepts the containing struct, and field operations behave as specified — so the header uses that form as designed.

## Risks / Trade-offs

- Union inactive-member reads are implementation-defined in the abstract; in practice both supported compilers treat trivially-copyable union members as bit-pattern views, which is the same mechanism every packed register view relies on. Mitigation: storage types are plain integers, sizes are `static_assert`ed, and the spike task validates both presets before adoption.
- Deleted copy-assignment may surface unforeseen assignment sites. Mitigation: deletion is a hard compile error (safe failure mode), and the audit above covers the sites found by inspection; the build is the check.
- `auto x = op->rs` would snapshot the storage word instead of aliasing the field. Mitigation: touched files use pointers to the containing struct and explicit types; a grep re-check is in the tasks.
- Interpreter-mode block execution reads fields per op, so extraction replaces byte loads with load+shift+mask. Mitigation: bench spot-check in both modes; the default JIT mode reads ops only at compile time and is unaffected. Packed ops are also denser in cache (288 B vs 480 B per block), which may offset extraction cost.
- No timing or accuracy assumptions change: `fetch_cycles` values, block boundaries, JIT compile thresholds, and fallback behavior are numerically identical. Register-image behavior is untouched in this change.

## Migration Plan

Land in three independently green steps: (1) `bit_field.h` plus foundation tests (additive, unused), (2) `CachedOp`/`CachedBlock` packing, (3) JIT registry packing. Each step builds and passes the suites listed in tasks.md. Rollback is a plain revert of the corresponding step; there is no persisted format or external interface to migrate.
