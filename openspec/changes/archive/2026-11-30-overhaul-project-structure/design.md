# Design

## Context

See `proposal.md` - Why. The current tree has one static library
(`psx2_base`) holding the foundation, every PS1 device, the debug server and
state layer, and the test harness, plus one executable that either runs a
headless loop or opens an SDL window. v1 still builds a second executable and
pulls fmt, spdlog, and `dolphin/BitField.h` into the dependency graph.

Constraints that shape the work:

- The core stays arena-based with no exceptions, no RTTI, and no general heap
  allocation; state lives in plain structs owned by the machine's persistent
  arena.
- Project headers use flat includes (`#include "base.h"`), and the build uses a
  standard-library-only precompiled header shared across targets.
- The build is Ninja single-config with presets; Windows presets require an
  MSVC developer environment.
- Specs are grouped by domain (`core/*`, `emulator/*`, `platform/*`,
  `testing/*`), and `openspec/changes/archive/` is history that must not be
  rewritten.

## Goals / Non-Goals

**Goals:**

- One emulator, one name (`psx`), one source root whose directories answer
  which spec governs a file.
- A core library that links without SDL3 and contains no frontend code.
- A headless CLI and a windowed application that are peers over a shared host
  layer, with one shared option table.
- Executable locations that do not depend on the source layout.

**Non-Goals:**

- No emulated behavior, state layout, or timing change; no new device work.
- No settings file, plugin system, or frontend abstraction beyond the function
  pointer interface described below.
- No Windows GUI-subsystem manifest for the windowed application; it stays a
  console-subsystem executable for this change.
- No packaging, installer, or install rules.
- No split of the OS socket layer out of the foundation (see Decisions).

## Decisions

### Source tree mirrors the spec domains

```
src/
  CMakeLists.txt
  .clang-format
  THIRD_PARTY_NOTICES.md
  core/       base, arena, strings, diagnostics, OS memory/time/file/socket
  emulator/   machine, cpu, bus, gpu, spu, cdrom, disc, mdec, timers, dma,
              interrupts, sio0/1, memory_card, gte, region, tty, trace_dev,
              mips_disasm, raster, color, sideload
  platform/   options + parse helpers, session/run loop, host frontend
              interface, debug server/state, agent protocol, RSP, schema
  app/        SDL window, audio, input, and the windowed entry point
  cli/        headless entry point
  tests/      unit tests, test harness, ROM runners
  tools/      benchmark and agent client
```

Rationale: `openspec/specs/` already organises capabilities as core, emulator,
platform, and testing. A file's directory then names its owning capability, and
the two new directories (`app/`, `cli/`) are the two frontends the change
introduces. Alternative considered: keep the flat `src/v2/` directory and split
only CMake targets. Rejected because the flat directory is the problem being
solved, and include paths would still not suggest a boundary.

`pch.h` moves to `core/` and stays standard-library-only. Flat includes are
kept; each target exports the layer directories it owns as include
directories. Alternative: path-qualified includes
(`#include "emulator/cpu.h"`). Rejected for the churn; the link graph, not the
include path, enforces the layering.

### Target graph

```
psx_core      STATIC  core/ + emulator/            (no SDL3, no stb)
psx_host      STATIC  platform/                    -> psx_core
psx_testing   STATIC  tests/ harness + runners     -> psx_core
psx_sdl       EXE     app/                         -> psx_host, SDL3 (private)
psx           EXE     cli/                         -> psx_host
psx_dbg       EXE     tools/debug_client.cpp       -> psx_host
psx_bench     EXE     tools/benchmark.cpp          -> psx_core
psx_test      EXE     tests/test_base.cpp          -> psx_host
psx_test_cpu / _gpu / _spu / _peterlemon           -> psx_testing
```

`ws2_32` stays public on `psx_core` because `base.h` owns the OS interface,
including the minimal TCP layer that the debug server uses. Splitting sockets
into a separate translation unit is a reasonable future cleanup but not part of
this change; the build-config requirement only needs the core to link without
SDL3.

`psx_dbg` and `psx_bench` link the smallest layer they need. A static
library's unused objects are not pulled into the link, so `psx_bench` linking
`psx_core` does not build a window.

### Peer frontends, no launcher

`psx` is headless by definition: it parses options, builds the machine, and
runs the session loop with a null frontend. `psx_sdl` does the same with the
SDL frontend. Neither starts the other.

Alternatives considered:

- A launcher that spawns `psx_sdl`. Rejected: adds executable discovery,
  process spawning, exit-code forwarding, and two-process debugging for no
  emulation benefit.
- One binary that picks a frontend at startup. Rejected: SDL becomes a hard
  build dependency of every run, and the headless build loses its value.

Consequence: `--headless` is removed; the CLI has no window mode. Documentation
and the CTest CLI cases are retargeted accordingly.

### One shared option table with per-frontend visibility

`platform/options.{h,cpp}` owns the `Options` value struct and one table of
options tagged with the frontends that accept them. The CLI sees the headless
set; the application sees the headless set plus the window options
(`--scale`, `--filter`, `--no-audio`, `--audio-stats`). Both call the same
parser, so numeric handling and diagnostics stay identical, and `--help`
prints only the options that frontend accepts.

Numeric helpers move from `cli.h` to `core/parse.h` so test runners and the
benchmark keep using them without depending on a frontend.

Alternative considered: duplicate parsers in `cli/main.cpp` and
`app/main.cpp`. Rejected because the option sets overlap almost completely and
would drift.

### Session loop takes a host interface

`platform/host_frontend.h` defines a plain struct of function pointers plus
`void* ctx`:

- `now_ns`, `pace(deadline)`
- `should_continue`
- `audio_wanted`
- `on_field_ready` (present for the window; dump tags/reset flags for headless)
- `pad_state`

`platform/session.{h,cpp}` owns boot, sideload handoff, TTY flushing, the
debug-server step gate, and the run loop that consumes the interface. The
windowed frontend runs the session on its worker thread and implements
`pace`, presentation, and audio; the headless frontend returns
`should_continue = true`, never paces, and reports zero audio wanted.

Memory and lifetimes: `HostFrontend` is a stack value created by each
entry point and valid for the session's lifetime; it owns nothing and
allocates nothing. `Options` is a value type. The machine's persistent arena,
its ownership, and device lifetime rules are unchanged.

Scheduling and timing: the windowed path keeps the current field pacing and
worker-thread model; the headless path stays unpaced and runs until killed.
No emulated clock or per-instruction cost changes.

Alternative considered: keep the two separate loops. Rejected because boot,
sideload, TTY polling, tag dumping, and debug stepping are already duplicated
and would drift as more frontends appear.

### PS-EXE sideload belongs to the emulator

`emulator/sideload.{h,cpp}` receives `PsxExe`, `psx_exe_load`, the sideload
hook address and predicate, and the boot budget constant. `test_harness`
keeps manifest loading, TTY output checks, and `harness_run_test`. The CLI and
the benchmark stop including test code.

### Rename policy

- The git history and `openspec/changes/archive/` are not rewritten. Old
  commits and archived plans keep the `psx2` wording.
- Runtime and build names use `psx`: project name, targets, binary names,
  window title, diagnostics, CLI help.
- `PSX_*` CMake variables keep the existing prefix, which now matches the
  project.
- `psx_exe_load` keeps its name: "PS-EXE" is the guest file format, not the
  product.
- Spec purpose lines that mention `psx2` are edited directly at archive time,
  because OpenSpec preserves purposes during archive.

### One runtime output directory

Set `CMAKE_RUNTIME_OUTPUT_DIRECTORY` to `${CMAKE_BINARY_DIR}/bin`. Docs then
refer to `out/build/<preset>/bin/psx` and `.../bin/psx_sdl` instead of a path
that encodes the source layout, and moving a frontend no longer invalidates
documentation.

### Windows subsystem stays console

The windowed application is built as a console-subsystem executable, so stdout
and stderr keep working under CTest and from a terminal. A GUI-subsystem
manifest and console-attach behavior are deferred.

## Risks / Trade-offs

- **A 78-file move hides a behavior change** -> the move is a separate commit
  that changes no code, and the full build plus CTest and the ROM manifests run
  before and after it.
- **Headless CI cannot open a window** -> windowed test coverage is limited to
  parse-time cases (`--help`, invalid values) that exit before SDL starts; the
  windowed smoke run is manual.
- **Stale build trees reference removed targets and old paths** -> document a
  clean reconfigure and, when CMake complains, deleting `out/build/<preset>`;
  the CPM cache may keep unused packages and is safe to delete.
- **Flat includes hide layer violations** -> the target graph is the
  enforcement; review include additions that cross layers.
- **Sockets stay in the core library** -> accepted for now; it costs only a
  `ws2_32` link dependency and no SDL dependency.
- **Two binaries surprise existing scripts** -> `--headless` and the old binary
  name are documented as removed, and the CLI remains the scriptable entry
  point.
- **PCH reuse across the new targets** -> keep one `pch.h` in `core/` and reuse
  it only from targets with identical compile options.

## Migration Plan

Five commits, each building and passing its tests:

1. Remove v1 and the packages only v1 used.
2. Rename `psx2` to `psx` in place.
3. Move sources into the layer directories; keep one library and one
   executable.
4. Split `psx_core`/`psx_host` and the CLI/application frontends; add the
   shared option table and host interface.
5. Sync specs, docs, and project context.

Rollback is a per-commit revert; no guest state, save format, or asset changes
are involved. Ordering matters: removing v1 frees the `psx` target name, and
the rename lands before the target split so each step stays reviewable.

## Archive-Time Follow-Ups

Edit these directly when the change is archived:

- Purpose lines mentioning `psx2`: `platform/host-cli`,
  `platform/debug-server`, `platform/agent-debug-interface`,
  `emulator/disc-boot`, `emulator/sideload`, `testing/gpu-harness`.
- `openspec/config.yaml` project context (drop the frozen v1 description).
- `AGENTS.md` repository layout, build commands, and the `PSX_BUILD_V2`
  mention.
- `BENCHMARK.md`, `docs/*.md`, `.vscode/launch.json`, and
  `tools/gen_debug_state.py` paths.

## Open Questions

None that change the specs or task order. Two deferrable cleanups are recorded
above: a GUI-subsystem windowed application, and splitting the OS socket layer
out of the foundation.
