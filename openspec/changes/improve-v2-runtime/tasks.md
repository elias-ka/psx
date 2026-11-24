# Tasks

## 1. Timer advance

- [ ] 1.1 Record the baseline: `psx2_bench --cycles 8000000 --path both` and
  `--path nocache`, five runs each, median and spread; also record
  `--profile` shares. Verify: the numbers are in `BENCHMARK.md` or the change
  notes with the host description.
- [ ] 1.2 Implement `timer_advance` as a next-event loop and route
  `timers_step` through it; leave the old per-tick body in the test code as
  the reference oracle. Verify: `psx2_test` builds and the existing timer,
  machine and CD-ROM tests pass.
- [ ] 1.3 Add a deterministic differential test over random `counter`,
  `target`, `mode`, `sub_cycles`/`ext_accumulator` and `ticks`; compare
  counter, `equf`, `ovff`, `one_shot_done`, `irq_line` and the IRQ mask.
  Verify: the test passes over at least one million cases and the edge matrix
  (`target` 0, `0xFFFF`, equal to counter; `ZRET`; `REPT`/`LEVL`) is explicit.
- [ ] 1.4 Re-run the benchmark from 1.1 and compare. Verify: the median
  scheduled rate improves beyond the recorded spread, the emulated cycle
  counts and test results are unchanged, and the numbers are recorded.

## 2. Machine digest and tile hashes

- [ ] 2.1 Add `fnv1a` and a digest over RAM, VRAM, SPU RAM and the CPU
  register file/PC; print it with `--digest`. Verify: two identical runs print
  the same line and a deliberately different RAM byte changes it.
- [ ] 2.2 Add 16x16 VRAM tile hashes and report the first differing tile on a
  mismatch; use the existing dump path for the image. Verify: an intentionally
  altered frame reports the expected tile coordinates and the dumped image
  matches the altered frame.
- [ ] 2.3 Add `--record-digest` and `--expect-digest`. Verify: a recorded file
  round-trips, a modified field fails with the field name, and `--digest-every
  N` still produces a comparable file for the same N.
- [ ] 2.4 Add a small digest test with known bytes and a fixed expected FNV
  value. Verify: the test passes in `psx2_test`.

## 3. Test registry and split

- [ ] 3.1 Replace the manual `main` calls with a `TestCase` table and add
  `--list`, `--filter <substring>` and per-test timing. Verify: no filter runs
  the full suite, a filter runs only matching names, and `--list` matches the
  table.
- [ ] 3.2 Track the current test name and include it in `check()` failures.
  Verify: a temporary local failure names the test, then remove the temporary
  failure.
- [ ] 3.3 Split the tests into `test_foundation.cpp`, `test_cpu.cpp`,
  `test_devices.cpp` and `test_disc.cpp` behind one `test_main.cpp`, and add
  them to the `psx2_test` target. Verify: `ctest --test-dir
  out/build/x64-windows -R psx2 --output-on-failure` passes and the test build
  uses multiple translation units.

## 4. Log categories and block ring

- [ ] 4.1 Add `LogCat`, the `log_mask`, the `--log` parser and the
  `--trace-cd`/`--trace-gpu` aliases; replace the ad-hoc trace prints. Verify:
  default output is unchanged, `--log cd` shows only CD lines, and the worker
  and main threads do not interleave a line.
- [ ] 4.2 Add the `{pc, cycle}` ring, arena-allocate it only when `--ring N`
  is given, and append per block in `machine_run`. Verify: the disabled path
  has no allocation and one branch per block; an enabled run stores entries.
- [ ] 4.3 Dump the ring tail on a test timeout or failure in the CPU, GPU and
  SPU runners. Verify: a forced tiny budget prints the last PCs and the CPU
  state.

## 5. ByteReader

- [ ] 5.1 Add `bytes.h` with the bounds-checked `ByteReader` and convert the
  PS-EXE header/payload load. Verify: the PeterLemon and CPU suites pass.
- [ ] 5.2 Convert the ISO directory-record reads to `ByteReader`. Verify: the
  disc boot tests pass.
- [ ] 5.3 Remove the duplicate `le32`/`read_u32le` helpers. Verify:
  `rg "read_u32le|le32" src/v2` finds only the reader implementation.

## 6. Hot layout experiment

- [ ] 6.1 Add per-block hit counters in a side array behind
  `--profile-blocks` and print the top 20 PCs. Verify: the report is produced
  and the default run allocates no counters.
- [ ] 6.2 Apply `alignas(64)` to `Machine`/`Cpu` and reorder the hot fields;
  benchmark five runs. Verify: keep only if the median clears the spread;
  record the result either way.
- [ ] 6.3 Move `CachedBlock::words` to a paranoid-only side array; benchmark
  five runs. Verify: `--paranoid` still validates blocks, the normal path is
  unchanged, and the median decides keep or revert.
- [ ] 6.4 Update `BENCHMARK.md` with the timer and layout results. Verify: the
  documented commands reproduce the recorded numbers.

## 7. Small standard-library wins

- [ ] 7.1 Replace the GTE leading-zero loops with `std::countl_zero`, keeping
  the LZCR `0`/`0xFFFFFFFF` cases. Verify: the GTE tests pass and the
  `LZCS`/`LZCR` behavior matches
  `ps1_docs/cpu/gte/geometrytransformationenginegte.md`.
- [ ] 7.2 Apply `std::clamp` where the types already match. Verify: the GTE,
  SPU and raster tests pass with no behavior change.
- [ ] 7.3 Use `std::source_location` in `check_fail`. Verify: a temporary
  failing `CHECK` reports the correct file and line, then remove it.
- [ ] 7.4 Make `file_read` use a 64-bit size (`std::ifstream` seek/tell or
  `std::filesystem::file_size`). Verify: the GPU/CPU manifest and BIOS reads
  still work and the size type is not `long`.
- [ ] 7.5 Add `StrBuilder` and use it in `join_path` and `dump_wav`. Verify:
  the disc tests pass and a WAV dump is written at the expected path.
- [ ] 7.6 Use `std::span` for `FileMap::data`/`Tty` views and `std::array` +
  `std::ssize` for fixed arrays where it is mechanical. Verify: the build and
  the full `psx2_test` suite pass.

## 8. Tooling

- [ ] 8.1 Add `.clang-tidy` with the focused check set and a `tidy` target.
  Verify: the target runs over `src/v2` and reports no errors.
- [ ] 8.2 Add `format` and `format-check` targets using the existing
  `.clang-format`. Verify: `format-check` passes on the changed files.

## 9. Integration

- [ ] 9.1 Run the full matrix: `ctest -R psx2`, PeterLemon, GPU and SPU suites
  on Windows Release; the Linux Release build; and the sanitizer preset if it
  is present. Verify: every suite passes and the results are recorded.
- [ ] 9.2 Run `openspec validate improve-v2-runtime --strict` and correct any
  artifact warnings. Verify: validation passes.
- [ ] 9.3 Review `BENCHMARK.md` and the change notes for the timer, layout and
  digest commands. Verify: every documented command runs as written.

## Workflow follow-up

- Archive the change after review confirms the implementation.
- Consider a timer-deadline change only if the event-loop advance still leaves
  a measurable timer share.
