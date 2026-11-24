# Design

## Context

See `proposal.md` for motivation. This design is shaped by three measurements
and one audit of the current tree:

- **Build cost.** On the reference machine (MSVC 14.52, `/O2 /std:c++latest`,
  five runs per file), an empty TU is 55-90 ms, a TU including `base.h`'s four
  standard headers is 340-390 ms, a `<print>` TU is 1.10-1.37 s, and a
  `<print>` TU with `/GL` is 1.5-2.3 s. Eleven v2 TUs include `<print>` and
  four include `<format>` via `str_format.h`. `base.h` is not the cost.
- **Where Arena and Str are used.** `machine_create` allocates roughly 5-6 MB
  of machine state from one persistent arena: 2 MB RAM, 512 KB BIOS, 1 MB
  VRAM, 512 KB SPU RAM, 128 KB memory card, MDEC buffers, and the block cache.
  `cpu.cpp`, `bus.cpp`, `gpu.cpp`, `spu.cpp`, `dma.cpp`, `gte.cpp`,
  `raster.cpp` and `mdec.cpp` contain no `Str` at all; `Str` lives in host,
  disc/CUE/ISO and test-code paths. Removing either would be a large diff with
  no build-time benefit.
- **UB audit.** `Str` reads an inactive union member, `GteColor` type-puns
  between `u32` and `u8[4]`, arena storage is used without starting object
  lifetimes, and `str_cut_head` can add zero to a null pointer. The remaining
  variable shifts checked out: LWL/LWR/SWL/SWR use `(addr & 3) * 8`, CPU `sa`
  is six bits, GTE `sf` is only 0 or 12, and the SPU noise shift is clamped to
  16.
- **CHECK distribution.** There are 130 non-test `CHECK`s. Roughly 30 sit in
  per-access functions (`bus_read*`, `dma_*`, `spu_*`, `interrupts_*`,
  `sio0_*`, `timers_*`, `gpu_read/write`); the rest are startup, host, or
  bounds checks.

## Goals / Non-Goals

**Goals:**

- Remove the known undefined behavior without changing emulated results.
- Make clean and incremental v2 builds materially faster with a standard,
  portable mechanism.
- Establish a cleanup convention that composes with early returns and the
  existing arena scratch scopes.
- Make the CHECK/DCHECK split follow the v2 rule and measure its hot-path cost.
- Make the CLI fail closed on malformed values.
- Make the no-UB rule verifiable with sanitizers.

**Non-Goals:**

- No removal or replacement of Arena, Str, `file_map`, or the OS layer.
- No `std::vector`/`std::string` in `Machine` or the device structs; no heap
  allocation in the core.
- No exceptions, RTTI, virtual dispatch, `std::function`, or `std::shared_ptr`.
- No modules, unity builds, or compiler-specific extensions.
- No emulated-cycle, device-timing, or hardware-behavior changes. GTE register
  values and PS-EXE/disc parsing results stay identical.

## Decisions

### 1. Keep Arena and Str; harden them instead of replacing them

Arena stays the owner of machine state. It is one reservation, committed on
demand, carved once at startup, and never touched in a frame. Replacing it
with `std::vector` would add dozens of heap allocations, non-trivial
destruction, and exception machinery to the core for no benefit. Str stays as
the host text type because it is already localized and its free-function API is
used by the parsers.

The only removals are dead API (`str_hash`, `str_span`) and manual scratch
scopes that should be guards.

*Alternatives considered:* remove both (rejected: large diff, no build-time
win, violates the arena convention); keep them exactly as-is (rejected: leaves
real UB).

### 2. Precompiled header for the standard library

Use CMake's PCH support with a `src/v2/pch.h` that contains only standard
headers:

```cpp
#pragma once
#include <array>
#include <bit>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <optional>
#include <print>
#include <span>
#include <string_view>
```

```cmake
target_precompile_headers(psx2_base PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/pch.h")
target_precompile_headers(psx2 PRIVATE REUSE_FROM psx2_base)
# ... one REUSE_FROM line per remaining v2 target
```

Measured effect: the `<print>` TU drops from 1.1-1.4 s to 42-66 ms, and the
`/GL` variant from 1.5-2.3 s to 50-180 ms. The artifact is about 84 MB per
configuration.

Rules:

- `pch.h` must stay standard-library-only. SDL, Windows, and project headers
  stay out so an SDL or device-header edit does not rebuild everything.
- All targets that reuse the PCH must have identical options and definitions.
  Every v2 target calls `psx2_set_compile_options`, so this holds; if a future
  target adds a definition, give it its own PCH or drop the reuse.
- `REUSE_FROM` is supported by CMake for MSVC and Clang. GCC may warn when it
  cannot reuse; the fallback is the same header on each target, at the cost of
  one PCH build per target.

*Alternatives considered:* remove `<print>` from the core TUs (rejected: the
host and tests still need it, and it is a smaller win); modules or unity builds
(rejected: build-system complexity and worse incremental behavior); no change
(rejected: ~1 s per formatting TU).

### 3. `Str`: one read-only member, no union, null-safe slicing

Current `Str` has `union { u8* data; char const* cdata; }`. The literal
constructor initializes `cdata` and every other function reads `data`. Reading
an inactive union member is UB, and `data` being `u8*` lets a view over a
literal be written through.

New layout:

```cpp
struct Str {
    char const* data = nullptr;
    iz len = 0;

    constexpr Str() = default;
    constexpr Str(char const* data, iz len) : data{data}, len{len} {}

    template <iz N>
    constexpr Str(char const (&s)[N]) : data{s}, len{N - 1} {}

    constexpr char operator[](iz i) const {
        DCHECK(i >= 0 && i < len);
        return data[i];
    }

    bool operator==(Str s) const {
        return len == s.len && (len == 0 || std::memcmp(data, s.data, (uz)len) == 0);
    }

    bool operator!=(Str s) const { return !(*this == s); }

    constexpr std::string_view view() const { return {data ? data : "", (uz)len}; }
    operator std::string_view() const { return view(); }
};
```

Slicing guards zero:

```cpp
inline Str str_cut_head(Str s, iz n) {
    DCHECK(n >= 0 && n <= s.len);
    if (n) {
        s.data += n;
        s.len -= n;
    }
    return s;
}
```

Ordering uses unsigned byte semantics:

```cpp
inline s32 str_compare(Str a, Str b) {
    iz n = a.len < b.len ? a.len : b.len;
    if (n) {
        if (int c = std::memcmp(a.data, b.data, (uz)n); c) {
            return c;
        }
    }
    return a.len < b.len ? -1 : a.len > b.len;
}
```

`char const*` is chosen over `u8 const*` because it matches `std::string_view`,
keeps the literal constructor `constexpr`, and removes casts at the text sites.
Byte comparisons go through `memcmp`, which is unsigned by definition. The
migration is about eight sites: `str_from_cstr`, `str_clone`, `str_to_cstr`,
`str_equal_fold`, `disc_iso.cpp` (`strip_name`), `disc.cpp` (cue map text) and
`tty.cpp` (two views).

`Cut` stays; it is a plain value type and has no UB.

*Alternatives considered:* keep the union (rejected: UB and mutable alias);
`u8 const*` (correct but keeps the casts); `std::string_view` throughout
(rejected: the parser needs a null-safe view and the free-function API, and the
change would be much larger).

### 4. `GteColor`: byte array plus explicit little-endian helpers

The union is replaced with an array that keeps the existing size and alignment:

```cpp
struct GteColor {
    alignas(u32) u8 c[4]; // R, G, B, CD
};

constexpr u32 gte_color_word(GteColor color) {
    return (u32)color.c[0] | ((u32)color.c[1] << 8) |
           ((u32)color.c[2] << 16) | ((u32)color.c[3] << 24);
}

inline void gte_color_set_word(GteColor* color, u32 word) {
    color->c[0] = (u8)word;
    color->c[1] = (u8)(word >> 8);
    color->c[2] = (u8)(word >> 16);
    color->c[3] = (u8)(word >> 24);
}
```

`alignas(u32)` preserves the union's 4-byte alignment, so `Gte`'s layout and
`sizeof` do not change. Add `static_assert(sizeof(GteColor) == 4 &&
alignof(GteColor) == 4)`. All `.c[i]` sites stay; the `.word` sites call the
helpers. Register packing is documented in
`ps1_docs/cpu/gte/geometrytransformationenginegte.md`; the values written and
read are unchanged.

*Alternatives considered:* keep the union (rejected: UB); named `r/g/b/cd`
fields (fine, but more churn and no benefit); read/write `u32` only and shift
at each use (also fine, but the array keeps the existing byte-oriented math).

### 5. Arena allocations start object lifetimes

A custom allocator returning `void*` is not in the standard's list of
operations that implicitly create objects, so `push_struct`/`push_array` should
start lifetimes explicitly:

```cpp
template <class T>
T* start_array(void* p, iz n) {
    return std::start_lifetime_as_array<T>((T*)p, (uz)n);
}
```

```cpp
#define push_array(a, T, n) \
    (start_array<T>(arena_push_zero((a), (iz)sizeof(T) * (iz)(n), (iz)alignof(T)), (iz)(n)))

#define push_struct(a, T) \
    (std::start_lifetime_as<T>(arena_push_zero((a), (iz)sizeof(T), (iz)alignof(T))))
```

`push_array_no_zero` uses `arena_push` and the same start. `Arena` itself is
started with `std::start_lifetime_as<Arena>(map)` before its fields are
assigned. All arena-allocated types are implicit-lifetime types. The project
is C++23, so the lifetime helpers are assumed available; there is no fallback.

Memory ownership does not change: the arena still reserves, commits and owns;
`ScopedDefer` is stack-only; the PCH and sanitizer preset have no runtime
representation.

*Alternatives considered:* leave the lifetime implicit (rejected: technically
UB); placement-new arrays (rejected: array placement new may add a cookie and
is easy to get wrong); allocate one `Machine` with `new` (rejected: heap in the
core, and it does not solve the sub-allocations).

### 6. `DEFER` is a standard RAII guard; `goto` is rejected

The cleanup convention is a small RAII type and a macro:

```cpp
namespace defer_detail {

template <class F>
struct ScopedDefer {
    explicit ScopedDefer(F callable) : fn{callable} {}
    ScopedDefer(ScopedDefer const&) = delete;
    ScopedDefer& operator=(ScopedDefer const&) = delete;
    ScopedDefer(ScopedDefer&&) = delete;
    ScopedDefer& operator=(ScopedDefer&&) = delete;
    ~ScopedDefer() { fn(); }

    F fn;
};

} // namespace defer_detail

#define PSX_DEFER_CAT_(a, b) a##b
#define PSX_DEFER_CAT(a, b) PSX_DEFER_CAT_(a, b)

#define DEFER(...) \
    [[maybe_unused]] const auto PSX_DEFER_CAT(defer_, __LINE__) = \
        ::defer_detail::ScopedDefer{[&]() { __VA_ARGS__; }}
```

Why this shape:

- `ScopedDefer` deletes copy and move. A guard that can be copied would run its
  body twice; a moved-from guard could run it at the wrong time.
- The helper macro is `PSX_DEFER_CAT_`, not `_STR_CONCAT`. Identifiers beginning
  with an underscore followed by an uppercase letter are reserved to the
  implementation; using them is not portable.
- `DEFER(...)` is variadic so a body containing a comma (a template argument
  list, for example) does not split the macro arguments.
- `__LINE__` is standard C++; `__COUNTER__` is a compiler extension and is not
  used. The cost is that two `DEFER`s on the same source line collide; wrap
  one in a block or split the line.
- The lambda is a local type; the destructor is inlined, there is no allocation,
  no virtual call, and no RTTI. It works with `-fno-exceptions`.
- The body must not contain `return`, `break` or `continue`; those belong to the
  lambda, not the enclosing function. It may read and write captured locals.
- Declare the guard after the objects it uses. A local declared later is not in
  scope at the macro, so the compiler rejects the mistake; a pointer whose
  pointee dies earlier is still the caller's responsibility.

Use it for resource cleanup, not for arena scratch scopes: `ScratchGuard`
already expresses "restore the arena position" and is the clearer tool there.
Use `DEFER` for `std::FILE*`, OS handles, SDL objects, and a success flag that
cancels a destructor action:

```cpp
bool keep = false;
DEFER(if (!keep) arena_pop_to(arena, mark));
...
keep = true;
return true;
```

`goto` is rejected as the house rule. It is standard and has no abstraction
cost, but it cannot cross initialized variables, it does not compose with
`ScratchGuard`/`ScopedDefer` in the same function, and the cleanup block
becomes shared mutable state across cases. It remains acceptable only inside a
pure-C OS function with no C++ objects and a single cleanup label, and even
there `DEFER` is preferred for consistency.

*Alternatives considered:* `goto` (rejected above); dedicated `ScopedFile`,
`ScopedMap`, `ScopedSdl` types (more code and more names for five call sites);
`std::unique_ptr` with a custom deleter (rejected: unique_ptr is banned and
heavier than a 12-line guard); `std::experimental::scope_exit` (not standard;
the Library Fundamentals TS is not the project's target).

### 7. CHECK is for release-critical invariants; DCHECK is for contracts

`CHECK` always executes. In a per-access function it adds a compare and a
branch on an invariant the caller already guarantees, plus code size and a cold
`check_fail` path. It is usually branch-predicted and nearly free, but "nearly
free" is not "free," and the v2 rule already says `CHECK` is for invariants
that must hold in every build.

Taxonomy:

| Kind | Macro | Examples |
| --- | --- | --- |
| Release-critical invariant: bounds, alignment, capacity, non-null before a dereference that would corrupt memory | `CHECK` | `channel < DMA_CHANNEL_COUNT`, `source < INTERRUPTS_SOURCE_COUNT`, `pos <= arena_pos`, `align > 0 && is_pow2`, `cache->blocks != nullptr`, `size <= capacity` |
| Pointer/parameter contract on an internal per-access function | `DCHECK` | `bus`, `cpu`, `gpu`, `dma`, `spu`, `sio0`, `timers`, `interrupts`, `cdrom`, `mdec` in `*_read`/`*_write`/`*_step` |
| Cold host boundary where a null is a host bug | `CHECK` | `machine_create(persistent)`, `disc_load(disc, error)`, `frontend_create(arena, gpu)`, `file_map(out)`, `bus_register(...)` |
| Redundant restatement after a preceding check in the same call chain | remove | duplicate null checks in tiny helpers |

Do not demote bounds checks that guard an array index, and do not remove a
check just because a test passes. The measurement is the tie-breaker, not the
only criterion:

- Run `psx2_bench --path scheduled` and `--path precise` five times before and
  after the change on an idle machine.
- Record the median and the run-to-run spread in the change notes.
- If the delta is inside the spread, the change is justified by clarity and
  code size, not throughput. If a specific check is measurably expensive,
  restructure that function rather than weakening a memory-safety check.
- The emulated cycle contract does not change: this is host time only. The
  `platform/build-config` throughput floor still applies.

*Alternatives considered:* keep every `CHECK` (rejected: violates the stated
rule and taxes hot accessors); remove every parameter check (rejected: loses
useful diagnostics); make hot functions take references (rejected: ripples
through every device and the C-style bus table).

### 8. CLI numeric parsing uses `std::from_chars`

One helper per width:

```cpp
bool parse_u32(Str text, u32* out) {
    if (text.len == 0) {
        return false;
    }
    u32 value = 0;
    auto const* first = text.data;
    auto const* last = text.data + text.len;
    auto [end, ec] = std::from_chars(first, last, value, 10);
    if (ec != std::errc{} || end != last) {
        return false;
    }
    *out = value;
    return true;
}
```

`from_chars` rejects a leading `+`, leading whitespace, and, for unsigned
types, a `-`, and it reports trailing characters through the returned pointer.
That is the fail-closed behavior in `platform/host-cli`. Range checks
(`--scale <= 8`, `--trace-field <= 0xFFFF`) happen after the parse. `--budget`
and `--cycles` use a `u64` variant.

*Alternatives considered:* keep `strtol`/`strtoul` (rejected: `-1` wraps and
trailing junk is ignored); `sscanf` (rejected: locale/whitespace behavior and
the same trailing-junk problem); `std::expected` (fine for a future API, but
not needed for a four-line helper).

### 9. Host deduplication

- Include `str_format.h` in every runner and the benchmark, and print `Str`
  through the existing `std::formatter<Str>`. Delete `print_str` and the manual
  `std::string_view((char const*)s.data, s.len)` casts.
- Share `split_fields(Str line, Str fields[4], iz count, iz* got)` between the
  three manifest parsers; each runner still builds its own entry struct.
- Share a `CommonOptions` plus `name_selected()` between the four runners; keep
  runner-specific options local.
- Add `[[nodiscard]]` to `file_read`, `file_map`, `disc_load`,
  `disc_boot_exe`, `psx_exe_load`, `manifest_load`, `harness_run_test` and the
  `parse_*` helpers.

This is deletion-heavy and has no runtime shape change.

### 10. Sanitizer preset

```json
{
  "name": "x64-linux-ubsan",
  "inherits": "x64-linux",
  "cacheVariables": {
    "CMAKE_BUILD_TYPE": "RelWithDebInfo",
    "CMAKE_CXX_FLAGS": "-fsanitize=undefined,address -fno-sanitize-recover=all -fno-omit-frame-pointer"
  }
}
```

UBSan catches invalid shifts, signed overflow, misaligned access and null
arithmetic; ASan catches lifetime mistakes around the arena. Run the four test
executables under it. MSVC has ASan but not UBSan, so Linux/clang is the
authoritative target. The preset is additive and does not touch the release
presets.

## Risks / Trade-offs

- **PCH reuse may fail when a target adds definitions.** → Keep the header
  standard-only and verify the reuse; fall back to one PCH per target, or
  `CMAKE_DISABLE_PRECOMPILE_HEADERS=ON` for a rollback.
- **PCH size and rebuild coupling.** → One artifact is ~84 MB per configuration;
  changing `pch.h` rebuilds every v2 TU. Keep it stable and never include
  project or platform headers.
- **Toolchain must provide the C++23 lifetime helpers.** → The project already
  requires C++23 and `std::print`; `std::start_lifetime_as` is part of the same
  baseline. No fallback is carried.
- **`DEFER` misuse** (two on one line, control flow in the body, or a pointer
  whose pointee dies first). → Document the rule in `AGENTS.md`; the compiler
  rejects the common cases, and code review covers the rest.
- **`from_chars` is stricter than the old parsers.** → `--scale +2` and
  `--budget 1000x` now fail. That is the intended contract; the spec records it.
- **Demoting a CHECK could hide a real null.** → Keep release-critical checks
  as `CHECK`, run the full suite and the sanitizer preset, and measure the hot
  path before deciding.
- **GteColor alignment.** → `alignas(u32)` preserves the old size and alignment;
  the `static_assert` makes a regression loud. The register semantics are
  unchanged per `ps1_docs/cpu/gte/geometrytransformationenginegte.md`.
- **Frontend partial-destroy.** → `frontend_destroy` must tolerate zeroed
  `texture`, `renderer`, `window`, `audio`, `frame_mutex` and `worker`; verify
  the SDL destroy functions are null-safe and add explicit checks if not.

## Migration Plan

1. Add the PCH and CMake wiring; measure a clean build and run `psx2_test`.
2. Rewrite `Str` and update the cast sites; run `psx2_test`.
3. Replace `GteColor`; run `psx2_test` and the JaCzekanski/GPU suites.
4. Start arena lifetimes; build and run the suites.
5. Add `ScopedDefer`/`DEFER`; convert `file_read`, `file_map`, `dump_wav`,
   the runners and `frontend_create`; use `ScratchGuard` for the remaining
   manual scratch scopes.
6. Apply the CHECK/DCHECK taxonomy and record the benchmark delta.
7. Switch the CLI parsers to `from_chars`, add rejection tests, and update the
   usage text if a value's acceptance changed.
8. De-duplicate the runners and add `[[nodiscard]]`.
9. Add the sanitizer preset and run the suites under it.
10. Update `AGENTS.md` with the `DEFER` rule and the allowed `base.h` template,
    then archive the change.

Each step is independently revertible. The PCH can be disabled without touching
code; the sanitizer preset can be ignored; the UB and cleanup changes are
localized to the files listed in the proposal.

## Open Questions

- Does `REUSE_FROM` accept the SDL3-linked `psx2` target on this CMake/MSVC
  combination? If not, the per-target PCH fallback is already planned.
- Is the hot-path CHECK delta above the benchmark's run-to-run spread? The
  taxonomy does not depend on the answer, but the recorded number informs
  future accessor design.
