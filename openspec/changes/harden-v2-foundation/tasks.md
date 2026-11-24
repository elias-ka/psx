# Tasks

## 1. Build: precompiled header

- [x] 1.1 Add `src/v2/pch.h` with the standard headers only, and wire
  `target_precompile_headers(psx2_base PRIVATE pch.h)` plus `REUSE_FROM
  psx2_base` on every other v2 target. Verify: configure and build
  `x64-windows-rel` (and `x64-linux-rel` where available) with no warnings or
  errors, and confirm the PCH artifact is produced once per configuration.
- [x] 1.2 Record the build-time effect in the change notes: clean build wall
  time and the compile time of one `<print>` TU before and after. Verify: the
  recorded numbers show the expected reduction, and `ctest --test-dir
  out/build/x64-windows -R psx2 --output-on-failure` passes.

## 2. Str: remove the union and the mutable alias

- [x] 2.1 Rewrite `Str` in `src/v2/base.h` with one `char const* data` member,
  a `constexpr` literal constructor, `view()`, `memcmp`-based equality/ordering,
  and a null-safe `str_cut_head`; delete the unused `str_hash` and `str_span`.
  Verify: build `psx2_test` and run it; `test_str` passes unchanged.
- [x] 2.2 Update the cast sites in `disc_iso.cpp`, `disc.cpp`, `tty.cpp`,
  `str_clone` and `str_to_cstr`; replace any remaining `(u8*)` view construction
  with `char const*`. Verify: `rg "cdata|\(u8\*\)" src/v2` finds no `Str`-related
  hits, and `psx2_test` passes.
- [x] 2.3 Add a foundation test for `str_cut_head(Str{}, 0)` and
  `str_take_tail` on an empty view. Verify: the test passes in a debug build and
  under the sanitizer preset from group 9.

## 3. GteColor: remove the type-punning union

- [x] 3.1 Replace the `GteColor` union with `alignas(u32) u8 c[4]` plus
  `gte_color_word`/`gte_color_set_word`, and add
  `static_assert(sizeof(GteColor) == 4 && alignof(GteColor) == 4)`. Verify:
  `psx2_test` builds and the GTE cycle test passes.
- [x] 3.2 Update the `.word` reads and writes in `gte.cpp` to the helpers.
  Verify: no `.word` access on `GteColor` remains, and the GTE/JaCzekanski test
  suite still passes where the ROMs are present.

## 4. Arena: start object lifetimes

- [x] 4.1 Add `start_array<T>` and use `std::start_lifetime_as` /
  `std::start_lifetime_as_array` in `push_struct`, `push_array`,
  `push_array_no_zero`, and `arena_create`. Verify: `psx2_test` arena tests pass
  and `sizeof(Arena)`/alignment are unchanged.
- [x] 4.2 Use the C++23 lifetime helpers unconditionally; there is no
  feature-test fallback. Verify: `psx2_test` builds and the arena tests pass.

## 5. DEFER and cleanup

- [x] 5.1 Add `ScopedDefer` and `DEFER(...)` to `base.h`: copy/move deleted,
  variadic body, `__LINE__` naming, project-prefixed concat macros, no reserved
  identifiers. Verify: a foundation test confirms LIFO order, normal-return and
  early-return execution, and that the guard is not copyable.
- [x] 5.2 Convert `file_read`, the Win32/POSIX `file_map`, `dump_wav`, and the
  runner `arena_destroy` paths to `DEFER`; use `ScratchGuard` for the remaining
  manual scratch scopes. Verify: `psx2_test`, `psx2_test_cpu --help` and
  `psx2_test_spu --help` pass, and no early return skips the cleanup.
- [x] 5.3 Convert the `frontend_create` failure ladders to one guarded
  teardown, and make `frontend_destroy` tolerate zeroed texture, renderer,
  window, audio, mutex and worker fields. Verify: build `psx2`, run
  `psx2 --help`, and do a windowed smoke run if a ROM is available.

## 6. CHECK and DCHECK taxonomy

- [x] 6.1 Record the baseline: run `psx2_bench --path scheduled` and
  `psx2_bench --path precise` five times on an idle machine and record the
  median and spread. Verify: the numbers are in the change notes, or the task
  states the ROM was unavailable and why.
- [x] 6.2 Keep `CHECK` for bounds, alignment, capacity and cold host
  boundaries; demote per-access pointer contracts in the bus, CPU, GPU, DMA,
  SPU, timers, SIO0, interrupts, CD-ROM and MDEC accessors to `DCHECK`; remove
  redundant restatements. Verify: no `CHECK(bus)`/`CHECK(gpu)`-style parameter
  check remains in a per-access function, and `psx2_test`, the PeterLemon suite,
  and the GPU/SPU suites pass in Release and in one Debug configuration (so the
  demoted `DCHECK` contracts are still exercised).
- [x] 6.3 Re-run both benchmark modes five times and compare with the baseline.
  Verify: the change notes record whether the delta is inside the run-to-run
  spread; no release-critical check was weakened.

## 7. CLI: fail-closed parsing

- [x] 7.1 Add `parse_u32`/`parse_u64` helpers over `std::from_chars` and use
  them in `main.cpp`, `benchmark.cpp` and the four runners; apply the documented
  ranges. Verify: `--budget 1000x`, `--budget -1`, `--scale 9`, a missing
  `--manifest` value, and `--bogus` all exit non-zero with a diagnostic, while a
  valid `--scale 2` and `--help` behave as before. Add these as CTest cases
  where the executable does not need a ROM.
- [x] 7.2 Add `[[nodiscard]]` to `file_read`, `file_map`, `disc_load`,
  `disc_boot_exe`, `psx_exe_load`, `manifest_load`, `harness_run_test` and the
  `parse_*` helpers. Verify: the warning-enabled build is clean and the tests
  pass.

## 8. Runner de-duplication

- [x] 8.1 Include `str_format.h` in every runner and the benchmark, delete
  `print_str`, and print `Str` through `std::formatter<Str>`. Verify:
  `rg "\(char const\*\).*\.data" src/v2` finds no per-runner formatting cast,
  and the test output still names each test.
- [x] 8.2 Share `split_fields` between the manifest parsers and share
  `CommonOptions`/`name_selected` between the runners, keeping each runner's
  schema local. Verify: a named test from each manifest still selects and runs,
  and the four suites pass.
- [x] 8.3 Remove the duplicated option/help loops where the shared helper fits,
  and keep the extra options local. Verify: `--help` output is unchanged apart
  from the stricter value text, and all runners build and pass.

## 9. Sanitizer verification

- [ ] 9.1 Add the `x64-linux-ubsan` preset with
  `-fsanitize=undefined,address -fno-sanitize-recover=all`. Verify: the preset
  configures and builds on Linux, and `psx2_test`, the PeterLemon runner and
  the GPU/SPU runners run without a sanitizer report.
- [ ] 9.2 Fix any reports and re-run the four suites until clean. Verify: the
  final sanitizer run is recorded in the change notes.

## 10. Documentation and integration

- [x] 10.1 Update `AGENTS.md` v2 conventions with the `DEFER` rule, the
  CHECK/DCHECK taxonomy, and the one additional template allowed in `base.h`.
  Verify: the document matches the implemented macros and the code follows it.
- [ ] 10.2 Run the full matrix: `ctest -R psx2`, PeterLemon, GPU and SPU
  suites on Windows Release, the Linux Release build, and the sanitizer suite.
  Verify: every suite passes and the results are recorded in the change notes.
- [x] 10.3 Run `openspec validate harden-v2-foundation --strict` and correct
  any spec or artifact warnings. Verify: validation passes with no errors.

## Workflow follow-up

- Archive the change after review confirms the implementation and the spec
  delta.
- Verify the archived `platform/host-cli` spec reflects the shipped CLI behavior.
