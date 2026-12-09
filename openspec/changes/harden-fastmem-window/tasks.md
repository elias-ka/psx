# Tasks

## 1. Windows window teardown releases the full reservation (D1)

- [x] 1.1 Correct the `MEM_PRESERVE_PLACEHOLDER` fallback constant to the SDK value `0x2` in `src/core/win32_base.cpp` and dynamically load `UnmapViewOfFileEx`; make `guest_window_create` fail (arena fallback) when it is unavailable, and verify the `x64-windows-rel` build of `psx_test` succeeds with fastmem still created on a host with the placeholder APIs.
- [x] 1.2 Rewrite Windows `guest_window_destroy` to unmap each view with `MEM_PRESERVE_PLACEHOLDER`, then free every remaining `MEM_RESERVE` fragment in `[base, base+size)` via a bounded `VirtualQuery` walk; leave the POSIX destroy path unchanged, and verify `psx_test`'s existing fastmem fallback/windowed checks still pass.
- [x] 1.3 Add a Windows-only regression test next to the existing fastmem machine test in `src/tests/test_base.cpp`: create and destroy a windowed machine repeatedly and verify with `VirtualQuery` that the destroyed window's range is fully `MEM_FREE`; verify with `ctest -R psx_base`.

## 2. Debugger writes invalidate cached and compiled code (D2)

- [x] 2.1 Bump `bus->code_generation` after successful RAM writes in the debug server write path (`src/platform/debug_server.cpp`), mirroring the sideload copy in `src/emulator/sideload.cpp:40`; verify the `x64-windows-rel` build of `psx_test` and `psx` succeeds.
- [x] 2.2 Add a regression test: build and compile a RAM block, patch its words through the debug write path, resume scheduled execution, and verify the new words execute; verify with `ctest -R psx_base` and confirm the PeterLemon suite still passes unchanged.

## 3. Sideload rejects loads beyond the active mirror window (D3)

- [x] 3.1 In `psx_exe_load`, when a guest window is active, reject loads whose `physical + size` exceeds `bus->ram_mirror_size` before copying; keep the arena-fallback validation unchanged; verify the `x64-windows-rel` build succeeds and normal in-mirror sideloads still boot.
- [x] 3.2 Add a test: shrink the mirror to `BUS_RAM_MIRROR_MIN`, attempt a PS-EXE load ending past it, and verify the load fails, host RAM bytes at the range are unchanged, and the process continues; verify with `ctest -R psx` (JaCzekanski sideload/TTY coverage included).

## 4. Mirror-write pinning and dedup (D6)

- [ ] 4.1 In `bus_set_ram_mirror_size`, `CHECK` the clamped size is a multiple of `BUS_RAM_MIRROR_MIN` (`ps1_docs/system/memorycontrol.md` DRAM_CTRL granularity); make `bus_set_ram_mirror_size` and `bus_set_bios_mirror` return early on unchanged values; verify the `x64-windows-rel` build succeeds.
- [ ] 4.2 Remove the `map_generation` bump from `bus_set_bios_cycles` (keep `code_generation`) in `src/emulator/bus.cpp`; verify with `ctest -R psx` that CPU/GPU/SPU suites pass with no cycle-count drift.
- [ ] 4.3 Add a test asserting `map_generation` and `code_generation` are unchanged after same-value mirror writes and after a BIOS-cycle change; verify with `ctest -R psx_base`.

## 5. Enforce mapping generations at JIT chain boundaries (D5)

- [ ] 5.1 In the generated chain fast path in `src/emulator/jit_x64.cpp`, compare `bus->map_generation` against the compile-time value and bail to the runner on mismatch; add the invariant comment at `bus_rebuild_pages` in `src/emulator/bus.cpp` (mapping changes only via block-ending device stores or between runs); verify the `x64-windows-rel` build of `psx_test_peterlemon` succeeds.
- [ ] 5.2 Verify no behavior drift: `ctest -R psx` passes (JIT differential, PeterLemon, JaCzekanski, GPU, SPU suites) and a `psx_bench --path jit` spot run completes at the pre-change rate within noise.

## 6. Reclaim JIT spans on eviction and teardown (D4)

- [ ] 6.1 Audit JIT backend ownership at call sites (`src/platform/launch.cpp`, test harnesses) and confirm where the final flush belongs; verify the audit result is recorded in the commit/PR description for this group.
- [ ] 6.2 Add a span index to `CachedBlock`, set it when `jit_compile` publishes a span, and add an optional backend `retire` hook called by `code_cache_build` when overwriting a slot so the fault handler ignores the retired span; verify the `x64-windows-rel` build succeeds and `ctest -R psx_jaczekanski_cpu` passes.
- [ ] 6.3 Add run-entry reclamation: release retired spans to the asmjit allocator and compact `spans[]`/`sites[]` at the existing safe point in `cpu_run_until` before `jit_bind`, only when retirements are pending; verify `ctest -R psx` passes, including patched-callsite execution after a reclaim.
- [ ] 6.4 Flush all spans at JIT teardown in `launch_finish` and the test harnesses that own a backend; add a churn test that compiles and evicts many blocks and verifies later blocks still compile (no permanent fallback); verify with `ctest -R psx_base` and the full `ctest -R psx`.

## 7. Integration verification

- [ ] 7.1 Build all targets (`cmake --build --preset x64-windows-rel --target psx_cli psx psx_test psx_test_cpu psx_test_peterlemon psx_bench`) with no new warnings, then run `ctest --test-dir out/build/x64-windows -R psx --output-on-failure` (20/20) and `psx_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt` (29/29, exit 0).
- [ ] 7.2 Spot-check the differential fastmem modes already in the suites (`--fastmem on/off` paths in `psx_test`, benchmark scheduled/JIT runs) to confirm guest state and cycles are unchanged by the teardown, invalidation, and reclaim changes.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived result: main specs for `platform/guest-window`, `emulator/sideload`, `emulator/block-execution`, and `emulator/jit-execution` reflect the deltas.
