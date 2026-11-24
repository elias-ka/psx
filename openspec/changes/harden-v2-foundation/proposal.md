# Proposal

## Why

The v2 foundation works, but it carries three kinds of debt that new device work
will copy if it is not paid down first: undefined behavior at type-punned
boundaries (`Str`, `GteColor`, arena object lifetime), a compile cost dominated
by `<print>`/`<format>` (measured at roughly 1.1-2.3 s per translation unit),
and repeated manual cleanup and CLI parsing in the host and test runners. MDEC
is landing now; hardening the base keeps the next subsystem from inheriting the
same patterns.

## What Changes

- Add a standard-library-only precompiled header shared by every v2 target.
  Measured on this machine: a `<print>` translation unit drops from 1.1-1.4 s
  to 42-66 ms (1.5-2.3 s to 50-180 ms with `/GL`). No runtime change.
- Make `Str` a read-only, union-free view: one `char const* data` member, no
  inactive-union reads, no null-pointer arithmetic in slicing, `memcmp`-based
  ordering. The free-function API and the `core/strings` requirements stay the
  same.
- Replace the `GteColor` union with a byte array plus explicit little-endian
  word helpers. Same register values, no type punning. Register packing:
  `ps1_docs/cpu/gte/geometrytransformationenginegte.md`.
- Start object lifetimes in arena allocations with
  `std::start_lifetime_as` / `std::start_lifetime_as_array`. The project is
  C++23, so the helpers are assumed available; there is no fallback path. The
  arena, its reservation policy, and the `core/arena` requirements stay the
  same.
- Add a small `ScopedDefer` RAII type and a `DEFER(...)` macro. Replace the
  manual cleanup ladders in `file_read`, `file_map`, `dump_wav`, the test
  runners, and `frontend_create`; use `ScratchGuard` consistently for arena
  scratch scopes. `goto` is explicitly rejected (see design).
- Replace ad-hoc `strtol` / `strtoul` / `sscanf` parsing in the host and test
  runners with `std::from_chars`. Malformed numbers, signs on unsigned options,
  trailing characters, and out-of-range values now fail closed. **Behavior
  change.**
- Add `[[nodiscard]]` to fallible host APIs, print `Str` through the existing
  `std::formatter<Str>` instead of per-runner `string_view` casts, and share the
  repeated manifest-field splitting and test-selection code between runners.
- Add a sanitizer CMake preset (`x64-linux-ubsan`: AddressSanitizer +
  UndefinedBehaviorSanitizer) so the no-UB rule is verifiable.
- Reclassify parameter checks. Keep `CHECK` for release-critical invariants
  (array bounds, alignment, buffer capacity) and cold host boundaries; move
  per-access pointer contracts in the bus/CPU/device hot paths to `DCHECK`,
  which compiles out under `NDEBUG`. Measure the delta with `psx2_bench` rather
  than arguing from cycle counts.
- **Out of scope**: removing Arena or Str, replacing `file_map` with standard
  IO (std has no memory mapping), moving core state to `std::vector`, enabling
  exceptions or RTTI, virtual dispatch, modules or unity builds, and the frozen
  v1 emulator under `src/common` and `src/core`.

## Capabilities

### New Capabilities
- `platform/host-cli`: how the v2 command-line entry points parse options:
  fail-closed numeric values, required values, unknown-option and help
  behavior.

### Modified Capabilities
<!-- None. core/arena, core/strings, core/diagnostics, and platform/memory keep
     their current requirements; this change hardens their implementation and
     does not alter the emulator behavior they describe. -->

## Impact

- `src/v2/base.h`, `base.cpp`, `win32_base.cpp`, `posix_base.cpp`: `Str`,
  `ScopedDefer`/`DEFER`, arena object lifetime, file cleanup.
- `src/v2/gte.h`, `gte.cpp`: `GteColor` layout and accessors.
- `src/v2/main.cpp`, `frontend_sdl.cpp`, `test_harness.cpp/h`,
  `cpu_test_runner.cpp`, `peterlemon_runner.cpp`, `gpu_test_runner.cpp`,
  `spu_test_runner.cpp`, `benchmark.cpp`: `DEFER`, formatter, `from_chars`,
  shared runner code, `[[nodiscard]]`.
- `src/v2/CMakeLists.txt`, `src/v2/pch.h`, `CMakePresets.json`: PCH wiring and
  the sanitizer preset.
- `src/v2/test_base.cpp`: foundation tests follow the `Str`/arena API; add
  rejection tests for the CLI contract.
- `AGENTS.md`: record the `DEFER` convention and the one new allowed template
  in `base.h` (documentation only).
