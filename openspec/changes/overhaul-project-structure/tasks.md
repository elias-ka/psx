# Tasks

## 1. Remove the v1 emulator and its dependencies

- [x] 1.1 Delete `src/common/`, `src/core/`, `src/main.cpp`, and `externals/dolphin/`; verify `git status` shows only deletions and `rg "src/common|src/core|BitField" --glob '!openspec/changes/archive/**'` returns nothing
- [x] 1.2 Drop the v1 target from the root `CMakeLists.txt` (`COMMON_SRC`, `CORE_SRC`, `add_executable(psx)`, its link libraries, `include_directories(externals)`, and the `PSX_BUILD_V2` option) and add `src/v2` unconditionally; verify `cmake --preset x64-windows` followed by `cmake --build --preset x64-windows-rel --target psx2 psx2_test` succeeds from an MSVC developer prompt
- [x] 1.3 Remove the fmt and spdlog packages from `externals/CMakeLists.txt`; verify a clean configure fetches only SDL3 and every v2 target still builds
- [x] 1.4 Remove `psx` from the `targets` build preset in `CMakePresets.json`; verify `cmake --build --preset x64-windows-rel` builds every remaining target
- [x] 1.5 Run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` and `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`; verify both pass with unchanged output

## 2. Rename psx2 to psx

- [x] 2.1 Rename the CMake project and targets (`psx2_base`→`psx_base`, `psx2`→`psx`, `psx2_dbg`→`psx_dbg`, `psx2_test*`→`psx_test*`, `psx2_bench`→`psx_bench`); verify a full build and that `psx --help` prints the new name
- [x] 2.2 Replace runtime strings: diagnostics in `base.cpp`, `dma.cpp`, `machine.cpp`, the window title and thread name in `frontend_sdl.cpp`, the help text in `main.cpp`, and the prose in `mips_disasm.h` and `frontend_sdl.h`; verify `rg psx2 src` returns nothing
- [x] 2.3 Rename the CTest cases (`psx2_cli_*`→`psx_cli_*`) and update the `-R psx2` commands in the docs; verify `ctest --test-dir out/build/x64-windows -R psx --output-on-failure` passes
- [x] 2.4 Rewrite the product name and the v1/v2 description in `AGENTS.md`, `BENCHMARK.md`, `docs/*.md`, and `openspec/config.yaml`; verify every command quoted in those files runs as written and no `psx2` remains outside `openspec/changes/archive/`
- [x] 2.5 Rename the scratch filenames in `test_base.cpp` (`psx2_*`→`psx_*`) and rerun `psx_test`; verify it passes and `rg psx2` only matches `openspec/changes/archive/`

## 3. Move sources into layer directories

- [x] 3.1 Create `src/{core,emulator,platform,app,cli,tests,tools}/` and `git mv` every file into its layer using the mapping in `design.md`; verify `src/v2/` is gone and the full build succeeds
- [x] 3.2 Move the target definitions to `src/CMakeLists.txt`, update the root `add_subdirectory(src)`, set per-layer include directories, set `CMAKE_RUNTIME_OUTPUT_DIRECTORY` to `${CMAKE_BINARY_DIR}/bin`, and keep the single `psx_base` library plus the existing executables; verify the build produces every binary under `out/build/x64-windows/bin/`
- [x] 3.3 Move `pch.h` into `core/` and keep `target_precompile_headers(... REUSE_FROM psx_base)` on every target; verify the build still reuses one PCH and compiles all targets
- [x] 3.4 Update `tools/gen_debug_state.py`: the output path moves to `platform/debug_state_schema.inc`, and the Clang invocation passes include paths for `core/`, `emulator/`, and `platform/`; verify `python tools/gen_debug_state.py --check` passes
- [x] 3.5 Update the executable and source paths in `BENCHMARK.md`, `docs/*.md`, `AGENTS.md`, and `.vscode/launch.json`; verify each documented command runs from the repository root
- [x] 3.6 Run the full build, `ctest -R psx`, and the PeterLemon, GPU, and SPU manifests; verify all pass with no behavior change

## 4. Split the core library and the peer frontends

- [x] 4.1 Move `PsxExe`, `psx_exe_load`, the sideload hook predicate, and the boot budget constant from `test_harness.*` into `emulator/sideload.{h,cpp}`; update the CLI, benchmark, and test callers; verify the build, `psx_test`, and the PeterLemon manifest pass
- [ ] 4.2 Add `platform/host_frontend.h` and `platform/session.{h,cpp}` covering boot, sideload handoff, TTY flushing, tag dumping, debug stepping, and the field loop; verify a headless boot still prints BIOS TTY output and a windowed run still presents frames
- [ ] 4.3 Split the library into `psx_core` (`core/` + `emulator/`), `psx_host` (`platform/`), and `psx_testing` (`tests/` harness), and fix each executable's link list; verify `psx_bench`'s link line contains no SDL3 and `psx_test` links `psx_host`
- [ ] 4.4 Add `app/main.cpp` and `cli/main.cpp`, move `frontend_sdl.*` into `app/`, add the `psx_sdl` executable, add the `PSX_BUILD_SDL` option (default on), move option parsing and the `Options` struct into a shared `platform/options.*` with per-frontend visibility, and remove `--headless`; verify `psx --help` lists no window options, `psx_sdl --help` lists them, and `psx --scale 2` is rejected
- [ ] 4.5 Retarget the CTest CLI cases at `psx` and `psx_sdl` (help, unknown option, missing value, invalid scale) and add a `PSX_BUILD_SDL=OFF` configure/build case for the CLI; verify `ctest -R psx` passes with SDL on and the headless-only tree builds
- [ ] 4.6 Update `AGENTS.md`, `BENCHMARK.md`, `docs/debugging.md`, `docs/agent-debugging.md`, and `docs/debug-state.md` for the two executables, the removed `--headless`, and the new paths; verify each documented command runs
- [ ] 4.7 Smoke-test the windowed application with a BIOS and a disc: verify the title reads `psx | <title>`, audio plays, the pad responds, and closing the window exits cleanly

## 5. Integration checks

- [ ] 5.1 Configure and build from a clean tree with `x64-windows` (and `x64-linux` where available), then run `ctest -R psx`, the PeterLemon manifest, the GPU manifest, and the SPU manifest; verify all pass
- [ ] 5.2 Run a headless disc boot, a `psx_dbg` session against a headless run, and `psx_bench --cycles 8000000 --path both`; verify the disc reaches the shell, the agent client connects, and the benchmark reports a rate
- [ ] 5.3 Run `openspec validate overhaul-project-structure --strict` and `openspec status --change overhaul-project-structure`; verify the change validates and every task is checked

## Workflow follow-up

- At archive time, edit the capability purpose lines that still say `psx2`: `platform/host-cli`, `platform/debug-server`, `platform/agent-debug-interface`, `emulator/disc-boot`, `emulator/sideload`, `testing/gpu-harness`.
- Archive the change after the integration checks pass.
