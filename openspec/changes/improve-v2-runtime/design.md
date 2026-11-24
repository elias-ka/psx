# Design

## Context

See `proposal.md` for motivation. The current tree gives the starting numbers
and the constraints:

- The timer step computes a tick count per channel and then calls
  `timer_tick` once per tick. The scheduler batches device fan-out every 32
  cycles, but the timer work is still three ticks per emulated cycle.
- A run of the existing `psx2_bench` on this machine reports precise
  19.4M cycles/s, scheduled 42.6M cycles/s (2.19x), and a profile split of
  cpu 21.0%, timers 21.8%, gpu 18.7%, other devices 38.6%. The absolute rates
  are host-load dependent; the shares are the useful part.
- Timer semantics and register behavior are documented in
  `ps1_docs/system/timers.md`. The GTE leading-zero rules are in
  `ps1_docs/cpu/gte/geometrytransformationenginegte.md`.
- `test_base.cpp` is one 2,123-line translation unit with 47 manual calls.
  GPU tests compare images; there is no machine-level digest.
- `file_read` uses `std::ftell` (32-bit `long` on Windows), and the GTE has
  two hand-written leading-zero loops.

## Goals / Non-Goals

**Goals:**

- Remove the per-tick timer cost while proving the new advance matches the
  reference loop on counter, flags, one-shot state and IRQ mask.
- Add a deterministic machine fingerprint and tile-level GPU hashes.
- Make the test binary selectable, timed and split across translation units.
- Make diagnostics filterable and give failures a short execution history.
- Harden binary parsing with one bounds-checked reader.
- Improve hot data layout only where the benchmark proves a win.
- Apply the small standard-library cleanups that are clearly safe.

**Non-Goals:**

- No fuzzing, CI matrix, or `PSX2_WERROR` (explicitly excluded).
- No emulated-timing, device, GPU or SPU algorithm changes.
- No save states, GDB stub, replay format, or new user-facing emulator
  behavior.
- No Arena/Str removal, no exceptions/RTTI, no heap in the core.

## Decisions

### 1. Timer advance: jump to the next event, keep the loop as the oracle

`timer_tick` increments, checks compare/overflow, sets flags, requests IRQ,
and resets on `ZRET`/overflow. The fast path finds the number of ticks until
the next event and only runs the event block when one is reachable:

```cpp
static void timer_advance(TimerChannel* ch, u32 ticks) {
    while (ticks) {
        u32 to_compare = (u16)(ch->target - ch->counter);
        if (to_compare == 0) {
            to_compare = 0x10000u; // target == counter: next compare after a wrap
        }
        u32 to_overflow = 0xFFFFu - ch->counter;
        u32 to_event = to_compare < to_overflow ? to_compare : to_overflow;

        if (ticks < to_event) {
            ch->counter = (u16)(ch->counter + ticks);
            return;
        }
        ch->counter = (u16)(ch->counter + to_event);
        ticks -= to_event;
        timer_event(ch); // flags, IRQ, one-shot, ZRET reset: same as timer_tick
    }
}
```

The formula is derived from the increment-first order in `timer_tick`:

- `to_compare` is the number of increments until `counter == target`. When
  `target == counter`, the next compare is after a full 65536-tick wrap.
- `to_overflow` is the number of increments until `0xFFFF`. Overflow resets
  the counter in the same tick.
- The loop runs once per event, not once per tick. The common case
  (`to_event` in the thousands) exits after one addition. The worst case is
  `ZRET` with a small target, where events are frequent but still no more
  numerous than ticks.

Edge cases the differential test must cover explicitly:

- `target == 0`, where the counter wraps through `0xFFFF` and is reset, so
  the compare at zero is never observed.
- `target == 0xFFFF`, where compare and overflow happen on the same tick.
- `target == counter`, including the overflow-first order.
- `ZRET` with compare before overflow, and no `ZRET` with overflow only.
- `REPT` and `LEVL` one-shot/latched IRQ behavior.
- `EXTC` dotclock/hblank and `PSCL /8` sub-cycle remainders.

The reference stays in the test code as a copy of the old `timer_tick` loop;
production does not carry both. The differential test uses a deterministic
xorshift64 PRNG (no `<random>` dependency) and compares counter, `equf`,
`ovff`, `one_shot_done`, `irq_line` and the returned IRQ mask over a large
random matrix.

Acceptance: the differential test passes, the existing suites pass, and
`psx2_bench --path both` is measured before and after. There is no emulated
cycle change; the timer registers and IRQ edges must be identical.

Follow-up, not part of this change: add a timer deadline to
`machine_deadlines` and sync the counter lazily on register reads. That skips
even the event loop, but it changes where time is materialized, so it needs
its own differential test.

*Alternatives considered:* keep the per-tick loop (rejected: measured 21.8%);
compute one closed form per batch without per-event handling (rejected: wrong
for `ZRET` with small targets and for compare/overflow on the same tick);
deadline-first (deferred until the event loop is proven).

### 2. Machine digest and tile hashes

Digest bytes with FNV-1a:

```cpp
inline u64 fnv1a(u64 h, void const* data, iz len) {
    auto const* p = (u8 const*)data;
    for (iz i = 0; i < len; i++) {
        h ^= p[i];
        h *= 0x100000001B3ull;
    }
    return h;
}
```

- `--digest` prints one line per field: `field=… ram=… vram=… spu=… cpu=…`.
  RAM is 2 MB, VRAM 1 MB, SPU RAM 512 KB, plus the CPU register file and the
  PC. Hashing is only done when the flag is present.
- `--record-digest PATH` writes the golden file; `--expect-digest PATH`
  compares and reports the first differing field.
- For GPU failures, hash a fixed 16x16 tile grid over VRAM. On a mismatch,
  report the tile coordinates and use the existing dump path to write the
  image. This localizes a regression without reference PNGs.
- `--digest-every N` limits the cost to every N fields.
- The digest is integer-only, so it is stable across compilers and hosts. It
  is versioned in the golden file; a legitimate rendering change updates it
  intentionally.

*Alternatives considered:* image diffs only (slower, asset-heavy, tolerant
thresholds hide small regressions); TTY-only (does not see rendering or
timing). The digest complements the existing image tests; it does not replace
them.

### 3. Test registry, filter and split

Use one explicit table, not static registration (initialization order and
linker sections are avoidable complexity):

```cpp
struct TestCase {
    char const* name;
    void (*fn)();
};

static TestCase const k_tests[] = {
    {"str", test_str},
    {"arena", test_arena},
    {"timers", test_timers_differential},
    // ...
};
```

`main` supports `--list`, `--filter <substring>` and prints the per-test
duration from `os_time_ns`. The current test name is kept in a global for the
`check()` failure message so a failure says which test failed.

Split the file by domain: `test_foundation.cpp` (Str, Arena, file helpers),
`test_cpu.cpp` (CPU, block cache, GTE), `test_devices.cpp` (bus, DMA, timers,
SIO0, card, CD-ROM, MDEC), and `test_disc.cpp` (disc/ISO). A header declares
the test functions; `test_main.cpp` holds the table. CMake adds the new TUs to
`psx2_test`. This keeps one executable and one CTest entry while letting the
build parallelize and making ownership clearer.

*Alternatives considered:* a `TEST` macro with static registration (order and
linker issues); one giant file (current, serial compile); separate
executables (more CTest plumbing for no gain).

### 4. Log categories and the block ring

A single mask keeps the format and the category in one place:

```cpp
enum class LogCat : u32 {
    Cdrom = 1u << 0,
    Dma = 1u << 1,
    Gpu = 1u << 2,
    Spu = 1u << 3,
};
inline u32 log_mask = 0;

template <class... Args>
void log(LogCat cat, std::format_string<Args...> fmt, Args&&... args) {
    if ((log_mask & (u32)cat) == 0) {
        return;
    }
    std::string text = std::format("[{}] {}\n", log_cat_name(cat),
                                   std::format(fmt, std::forward<Args>(args)...));
    std::osyncstream(std::cerr) << text;
}
```

`std::osyncstream` is standard C++20 and keeps worker/main output from
interleaving without a project mutex. Formatting happens only after the mask
check. `--log cd,dma,gpu` sets the mask; `--trace-cd` and `--trace-gpu`
become aliases. Replace the ad-hoc `[cd]` prints and the two trace booleans.

The ring is a fixed array of `{ pc, cycle }` entries (optionally the opcode)
allocated from the persistent arena only when `--ring N` is given. `machine_run`
appends per block behind a single enabled check. The harness and the GPU/SPU
runners dump the tail on timeout or failure. This gives a failure a short
history without a full trace log.

*Alternatives considered:* a full instruction log (too large, slows the hot
path); `printf` with a mutex (works, but `osyncstream` is standard and avoids
the lock in the common single-thread case); no ring (failures stay opaque).

### 5. `ByteReader` for binary formats

```cpp
struct ByteReader {
    std::span<u8 const> bytes;
    iz pos = 0;

    bool read(void* dst, iz n) {
        if (n < 0 || pos > (iz)bytes.size() || n > (iz)bytes.size() - pos) {
            return false;
        }
        mem_copy(dst, bytes.data() + pos, n);
        pos += n;
        return true;
    }

    bool u16le(u16* out);
    bool u32le(u32* out);
    bool skip(iz n);
};
```

Use it for the PS-EXE header (read the fixed offsets, skip the 0x800-byte
header, copy the payload) and for ISO directory records (record length,
name length, LBA, size, flags). The reader is non-owning; the input buffer
must outlive it. CUE and manifests stay on `Str` because they are text.

*Alternatives considered:* keep the raw pointer helpers (duplicated
`le32`/`read_u32le` and hand-checked bounds); a span-only API (callers do the
position arithmetic, which is what we are removing).

### 6. Hot layout and block-cache experiment

This is measurement-first; each item is kept only if the benchmark improves
beyond run-to-run noise:

- `alignas(64)` on `Machine` and `Cpu`, and reorder `Machine` so `cpu`, `bus`,
  `cache`, `gpu` are contiguous with the cold devices last. Do not align
  `CachedBlock` itself to 64; that would pad every 272-byte entry to 320 and
  waste 192 KB.
- Move `CachedBlock::words[16]` to a parallel `u32* words` array allocated
  only when `--paranoid` is enabled. The lookup index is already
  `(pc >> 2) & (BLOCK_CACHE_BLOCKS - 1)`, so the side array is indexed the
  same way. This removes 64 bytes per block (256 KB total) and one cache line
  of pressure in the normal path.
- Add per-block hit counts in a separate `u32* hits` array behind
  `--profile-blocks`; print the top 20 PCs at exit. A counter inside
  `CachedBlock` would grow the hot structure, so it stays out of line.

Gate: `psx2_bench --path both` and `--path nocache`, five runs, median and
spread. Revert any item that does not clear the spread. Do not combine this
with the timer change in the same measurement run.

*Alternatives considered:* pack `CachedOp` more tightly (risky, needs its own
measurement); profile-guided optimization (toolchain-specific, not portable);
SIMD (no standard portable route, and the auto-vectorizer needs a cleaner
loop first).

### 7. Small standard-library wins

- `std::countl_zero` replaces the GTE loops:
  `count_leading_zeroes_32(value)` becomes `(u32)std::countl_zero(value)`, and
  `normalization_shift_16(value)` becomes
  `value == 0 ? 0 : (u32)std::countl_zero((u16)value)`. The LZCR special cases
  for `0` and `0xFFFFFFFF` stay. The GTE page remains the reference.
- `std::clamp` replaces hand-written saturation where the operand types
  already match; use explicit template arguments when widening to avoid an
  accidental unsigned comparison.
- `std::source_location` replaces `__FILE__`/`__LINE__` in `check_fail`:
  `CHECK(cond)` calls `check_fail(std::source_location::current(), #cond)`.
  This is a cold path; code size is the only trade-off.
- `file_read` uses a 64-bit size. Use `std::ifstream` with
  `seekg`/`tellg`, or `std::filesystem::file_size` plus a read. Keep the
  arena allocation and the `Str` result.
- `StrBuilder` is a fixed-capacity append helper with an overflow flag:
  `sb_append(StrBuilder*, Str)`, `sb_char`, `sb_view`. Use it for
  `join_path` and `dump_wav` instead of manual length arithmetic. No
  allocation; the caller supplies the buffer.
- `std::span` for `FileMap::data` and `Tty` views; `std::array` plus
  `std::ssize` for fixed arrays. These are mechanical and low risk.

*Alternatives considered:* leave the loops (slower, but correct); use
`std::filesystem` for all paths (more correct on Windows, but a larger change
than this needs); introduce a general string builder that allocates (the
stack builder covers the two call sites).

### 8. Tooling

- Add `.clang-tidy` with a focused set (`bugprone-*`, `performance-*`,
  `readability-*` minus the noisy ones) and a `tidy` target that runs on the
  v2 sources. Do not put it on the normal build; it is slow.
- Add `format` and `format-check` targets using the existing
  `.clang-format`. No CI matrix.
- No fuzzing, no `PSX2_WERROR`, no CI per the agreed scope.

## Data Layout and Lifetimes

- The timer fast path changes no state layout; only the update order is
  batched. `TimerChannel` fields and their meanings are unchanged.
- The digest is computed on demand and stored on the stack; it owns nothing.
- The test registry is a `constexpr`/static array of function pointers; no
  allocation.
- The log mask is a global `u32`; the sink formats on the stack. The ring is
  arena-backed when enabled, and the `Machine` holds only a pointer, capacity
  and head/tail.
- `ByteReader` is a non-owning view with a position; input buffers own the
  bytes.
- `StrBuilder` is a non-owning fixed buffer; the caller owns the storage.
- The block-cache side arrays (`words`, `hits`) are arena-backed by
  `code_cache_init` and are null when the feature is off.

## Risks / Trade-offs

- **Timer off-by-one at compare/overflow.** → Keep the old loop as a
  test-only oracle and cover the edge matrix; run the existing suites and the
  benchmark before and after.
- **Timer event storms with `ZRET` and a tiny target.** → The loop is still
  bounded by the number of events, never more than ticks; measure the worst
  case in the differential test.
- **Digest brittleness.** → Version the golden file, localize with tile hashes,
  and update intentionally when rendering legitimately changes.
- **Logging interleaving from the worker and main thread.** → Use
  `std::osyncstream`; format only after the mask check.
- **Ring overhead when enabled.** → Disabled by default; one check per block;
  capacity fixed and small.
- **Layout changes with no gain.** → Revert per the benchmark gate; do not
  mix with the timer measurement.
- **`std::source_location` code size.** → Cold path; measure the binary size
  if it matters.
- **`std::clamp` type mismatches.** → Explicit template arguments and the
  existing tests.
- **Splitting the test file changes CTest identity.** → Keep one executable
  and one `psx2_base` test entry; only the sources change.

## Migration Plan

1. Timer advance + reference differential test + benchmark record.
2. Digest/tile hashes and record/expect modes.
3. Test registry, filter/list/timing, and the file split.
4. Log categories and the block ring.
5. `ByteReader` for PS-EXE and ISO.
6. Layout experiment, measured and kept/reverted item by item.
7. Small standard-library wins.
8. `clang-tidy`/`clang-format` targets.
9. Update `BENCHMARK.md`, run the full suites, validate, archive.

Each step is independently revertible. The timer change is the only one that
touches device timing, and it has a dedicated oracle; the rest are
observability, parsing, or tooling.

## Open Questions

- After the event-loop advance, is a timer deadline in the scheduler still
  worth it? Measure first; it can be a follow-up change.
- Should the tile hash cover raw VRAM or the displayed framebuffer? Start with
  VRAM and add the display view only if the GPU tests need it.
- Does `std::osyncstream` order output acceptably on both Windows and Linux?
  If not, fall back to a small mutex around the formatted buffer.
- Does the `words` side array actually improve the benchmark? Keep or revert
  on the measured spread.
