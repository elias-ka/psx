# Proposal

## Why

The repository still describes two emulators: the frozen v1 tree
(`src/common/`, `src/core/`, `src/main.cpp`) and the v2 rewrite
(`src/v2/`). v1 is unused but keeps a second executable, two logging
dependencies, and a vendored bitfield header in the build, and it forces the
"v2" name into every target, path, and document. The v2 tree is still one flat
directory compiled into one static library, so the emulated core, the SDL
window, the debug endpoints, and four ROM runners are one blob with no
enforced boundary.

The emulator is now the v2 implementation. Collapse the repository around it:
one emulator, named `psx`, split into an emulated core, a shared host layer,
and two peer frontends (a headless CLI and a windowed SDL application).

## What Changes

- Remove the v1 emulator: `src/common/`, `src/core/`, `src/main.cpp`, the
  `psx` CMake executable, and the `PSX_BUILD_V2` switch.
- Remove the dependencies only v1 used: fmt, spdlog, and
  `externals/dolphin/BitField.h`. Keep SDL3 and the vendored stb headers.
- Rename the product from `psx2` to `psx`: project name, CMake targets
  (`psx`, `psx_core`, `psx_host`, `psx_sdl`, `psx_dbg`, `psx_test*`,
  `psx_bench`), window title, diagnostics, CLI help, docs, and spec text.
  **BREAKING** (internal only): include-root layout, target names, and
  executable paths change.
- Split the sources into layers: `core/` (arena, strings, diagnostics, OS
  memory), `emulator/` (PS1 subsystems, machine, PS-EXE sideload),
  `platform/` (shared option table, boot/run session, debug server and state,
  agent protocol, RSP framing), `app/` (SDL window, audio, input),
  `cli/` (headless entry point), `tests/`, and `tools/`.
- Split the build into a core library (`psx_core`), a host library
  (`psx_host`), and peer executables: `psx` runs headless and `psx_sdl` runs
  windowed. Both link `psx_host`; neither launches the other.
- Move the PS-EXE loader and the BIOS sideload hook out of the test harness
  into `emulator/sideload`, so the product does not link test code.
- Give every executable one documented runtime output directory.

Explicitly out of scope:

- No emulated hardware, timing, CPU, GPU, SPU, CD-ROM, DMA, or boot behavior
  changes; no new test ROMs; `ps1_docs/` is untouched. No hardware reference is
  needed because no device behavior changes.
- No arena or memory-lifetime change: the machine keeps its persistent arena
  and the existing ownership rules.
- No new third-party dependency, and no GUI feature work in the SDL
  application; it keeps today's window, audio, input, and debug behavior.
- No rewrite of `openspec/changes/archive/`: archived plans remain as written.

## Capabilities

### New Capabilities

None. The change restructures the build and the two frontends; it does not add
a durable behavior that deserves a new capability.

### Modified Capabilities

- `platform/build-config`: adds the build-structure contract — one emulator
  implementation, a core library that links without SDL3, a windowed
  application built as its own executable, and only the packages the emulator
  uses.
- `platform/host-cli`: the CLI and the windowed application become separate
  peer frontends over one shared option table; window-only options move to the
  application; help and rejection behavior are per frontend.
- `platform/display`: the window title becomes `psx | <title>` or `psx`.
- `platform/agent-debug-interface`: the product name and the `psx_dbg` client
  name in its requirements.
- `platform/debug-server`: the product name in its requirements.
- `platform/debug-state`: the product name in its requirements.

Capability purpose lines that mention `psx2` (`platform/host-cli`,
`platform/debug-server`, `platform/agent-debug-interface`, `emulator/disc-boot`,
`emulator/sideload`, `testing/gpu-harness`) are updated at archive time,
because OpenSpec preserves established purposes during archive.

## Impact

- Removed: `src/common/`, `src/core/`, `src/main.cpp`,
  `externals/dolphin/`, the fmt and spdlog CPM blocks.
- Moved: every file under `src/v2/` into `src/{core,emulator,platform,app,cli,tests,tools}/`;
  new `emulator/sideload.{h,cpp}` and `platform/session.*`; new
  `app/main.cpp` and `cli/main.cpp`.
- Build: root `CMakeLists.txt`, `src/CMakeLists.txt`, `CMakePresets.json`,
  `externals/CMakeLists.txt`, `tools/gen_debug_state.py`.
- Docs and project context: `AGENTS.md`, `BENCHMARK.md`, `docs/*.md`,
  `openspec/config.yaml`.
- Tests: `psx_test`, `psx_test_cpu`, `psx_test_peterlemon`, `psx_test_gpu`,
  `psx_test_spu`, `psx_bench`, plus CTest CLI cases retargeted at `psx` and
  `psx_sdl`.
- No emulator state layout, save format, or observable game behavior changes.
