# Tasks

Each numbered item is one logical commit (AGENTS.md: one commit, one
purpose). Verify builds from a Visual Studio developer prompt with
`cmake --preset x64-windows` + `cmake --build --preset x64-windows-rel`
(full build, no `--target` subset) and `ctest --test-dir
out/build/x64-windows -R psx --output-on-failure` unless a task states a
narrower check; confirm which ROM suites were actually registered (BIOS/
manifest-gated suites may skip — see AGENTS.md "Build and test").

## 1. Enforcement gates

- [x] 1.1 Fix any warnings surfaced by `/W4`/`-Wall -Wextra` in the current tree, one warning class per commit; verify with a full Release build and `ctest -R psx` green
- [x] 1.2 Add `PSX_WERROR` option in `cmake/CompilerWarnings.cmake`/`psx_set_compile_options` (`/WX` MSVC, `-Werror` Clang/GCC), default ON in the `x64-windows`/`x64-linux` presets; verify a deliberately introduced warning fails the preset build and passes with `-DPSX_WERROR=OFF`
- [x] 1.3 Register `psx_debug_state_check` as a `ctest` test and add the schema check to `.github/workflows/release.yml`'s test step; verify `ctest -R psx -N` lists it, a hand-staled `debug_state_schema.inc` fails it, and the regenerated file passes

## 2. Dead state removal + schema regeneration

- [x] 2.1 Remove `SpuVoice::vol_left_reg`/`vol_right_reg` writes and fields (`spu.h`, `spu.cpp`); verify full build + `ctest -R psx` green (SPU ROM suites where registered)
- [x] 2.2 Remove write-only `Cdrom::hchpctl` and `Gpu::vram_upper_enable`; verify full build + `ctest -R psx` green
- [x] 2.3 Remove `Gpu::copy_pixels`/`read_count` duplicates (keep `copy_remaining`/`read_remaining` as the single source) and dead `JitCallsite` fields (`width`/`sign`/`dst`/`load_mode`); verify full build, `ctest -R psx`, and `./out/build/x64-windows/bin/psx_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt` green
- [x] 2.4 Remove unreachable `CARD_PHASE_READ_END`/`CARD_PHASE_WRITE_END` phases; verify full build + `ctest -R psx` green
- [x] 2.5 Regenerate `src/platform/debug_state_schema.inc` via `tools/gen_debug_state.py` and verify `ctest -R psx` (including the new schema check from 1.3) passes with the removed paths absent

## 3. Named constants and DMA decode unification

- [ ] 3.1 Introduce named cycle constants (`BUS_RAM_DATA_CYCLES`, BIOS fast/slow, divide latency in `cpu.cpp`) and derive the three JIT `cost-1` immediates from them; verify existing bus-cost pins in `psx_test` and PeterLemon CPU suite pass unchanged
- [ ] 3.2 Name `DMA_ADDRESS_MASK`/`DMA_BLOCK_WORDS_WRAP` and route GPU/CD-ROM/SPU BCR decoding through `dma_block_words()`; verify `ctest -R psx` and PeterLemon CPU suite green with no behavior change

## 4. Startup and ownership

- [ ] 4.1 Defer `bus_rebuild_pages` during region registration (single rebuild after the last `bus_register` in `machine_create`); verify `ctest -R psx` and PeterLemon green and that a `psx_test_cpu` BIOS boot still works where registered
- [ ] 4.2 Change `Cdrom` to hold `Disc const*`; update `cdrom_init`/`cdrom_reset` (drop the stack copy) and document the host lifetime requirement on `machine_create`; verify full build, `ctest -R psx`, and PeterLemon green

## 5. Trace gating and sampling

- [ ] 5.1 Install `machine->debug_trace` only for an attached JSON client with trace requested (never in RSP mode, cleared on detach/destroy); verify with `psx_dbg` per `docs/agent-debugging.md` that a trace request still captures accesses and an idle listener run matches a plain run's field rate
- [ ] 5.2 Sample pad input only at SIO0 phase 0 in `sio0_exchange`; verify `ctest -R psx` green including SPU/SIO ROM suites where registered

## 6. Hygiene

- [ ] 6.1 Fix the stale 256-cycle comment in `machine.h` to match `MACHINE_DEVICE_BATCH_CYCLES = 768`; verify by reading the comment against the constant (docs-only commit)
- [ ] 6.2 Add `static_assert` that `CHANNEL_NAMES` in `log.cpp` matches `Channel::Count`, and check the reopen `fopen` result in `LogFileSink::truncate()`; verify full build + `ctest -R psx` green
- [ ] 6.3 Warn on unknown INI sections/keys in `settings.cpp` load (matching the existing bad-value warnings, via `LOG_` channels not `std::print`); verify by loading a hand-written ini with an unknown key through `psx --help`-adjacent startup path and observing the warning, plus `ctest -R psx` green

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived result.
