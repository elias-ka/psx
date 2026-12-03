# Design

## Context

See `proposal.md` for motivation. The constraints that shape this design come
from the current tree, not from the emulator:

- `CMakePresets.json` already defines `x64-windows` (MSVC, Ninja) and
  `x64-linux` (clang, Ninja) Release presets with LTO, and both set
  `CMAKE_BUILD_TYPE=Release` plus explicit optimization flags.
- The windowed target links SDL3 statically (`SDL_SHARED=OFF`) and copies
  `externals/fonts/Inter-*.ttf` beside the binary in a post-build step. There is
  no SDL runtime to ship.
- `psx.exe` imports `VCRUNTIME140.dll` and `MSVCP140.dll`: the build currently
  uses the dynamic MSVC CRT.
- The application writes `psx.ini` beside the executable
  ([settings.cpp:379](D:\source\psx\src\platform\settings.cpp:379)), so a
  portable directory is the natural unit of distribution.
- There is no `.github/`, no `install()` rule, no CPack configuration, and no
  version value anywhere in the build.
- The ROM suites are gated on files: the BIOS-dependent tests are only added
  when `roms/SCPH1001.BIN` exists, while the PeterLemon and GPU tests only need
  the two pinnable submodules.

## Goals / Non-Goals

**Goals**

- One workflow file that turns `v<semver>` into downloadable archives and a
  published GitHub Release, reproducible from a local `cmake --install`.
- A package contract expressed once, in CMake install rules, that the workflow
  only stages and compresses.
- Binaries that identify themselves in `--version` and in the window title.

**Non-Goals**

- Installer formats, signing, auto-update, macOS, ARM64, nightlies.
- Any change to emulator behavior or to `psx_core`.

## Decisions

### 1. One workflow, tag-triggered, with manual dispatch

`.github/workflows/release.yml` triggers on `push` of tags matching `v*` and on
`workflow_dispatch`. A `build` job runs the platform matrix; a `publish` job
runs only for tag pushes (`if: startsWith(github.ref, 'refs/tags/v')`) and owns
the `contents: write` permission. The build job gets `contents: read` only.
Alternatives: release-please/semantic-release (adds a second version source and
a bot commit), or a separate workflow per platform (duplicates the matrix).

### 2. Pin runner labels

Windows uses `windows-latest` (currently Windows Server 2025 with VS 2022) and
Linux uses `ubuntu-26.04`. Both labels are pinned rather than floating through
`ubuntu-latest`, because `ubuntu-latest` migrated to 26.04 in November 2026 and
that migration changed compilers and packages mid-stream. Ubuntu 26.04 is GA
(September 2026) and its glibc becomes the documented Linux baseline; the cost
is that the archive does not run on Ubuntu 24.04 or older. If older support is
needed later, build inside an `ubuntu:22.04` container instead of switching the
runner.

Windows needs a `cl.exe` environment because the preset names `cl.exe`
directly. The workflow uses `ilammy/msvc-dev-cmd` pinned to a commit SHA;
alternatives (a Visual Studio generator preset, or a hand-written `vcvars64`
`cmd` wrapper) either slow the build or hard-code an install path.

### 3. Static MSVC CRT for every Windows Release build

Add `CMAKE_MSVC_RUNTIME_LIBRARY: "MultiThreaded"` to the `x64-windows` preset.
This makes the local preset and the CI release identical and removes the
redistributable requirement outright. Alternatives: shipping the VC redist
inside the zip (turns a portable archive into an installer) or documenting
"install the redist first" (breaks the clean-machine guarantee in the spec).
The Linux side already links only glibc/libstdc++ because SDL3 is static and
`dlopen`s its X11/audio backends.

### 4. Packaging through CMake install rules, staged by the workflow

Add install rules for the release surface only:

```
install(TARGETS psx psx_cli RUNTIME DESTINATION .)
install(DIRECTORY externals/fonts/ DESTINATION fonts FILES_MATCHING PATTERN "*.ttf")
install(FILES README.md DESTINATION .)
install(FILES UNLICENSE DESTINATION .)
install(DIRECTORY LICENSES/ DESTINATION LICENSES)
```

The workflow runs `cmake --install <build> --prefix stage/psx-<v>-<os>-<arch>`
and compresses with `cmake -E tar`. Install rules are the single source of
truth: tests, `psx_bench`, `psx_dbg`, `psx.ini`, stale shader tools, and PDBs
never enter the stage because nothing installs them. Alternatives: CPack (a
second naming/manifest layer for no gain on a plain directory), or a
hand-written copy list per platform (drifts from the target list).

### 5. Version metadata

`project(psx VERSION 0.1.0)` supplies the default. `src/version.h.in` is
`configure_file`d to `<build>/generated/psx/version.h`, which defines
`PSX_VERSION` as a string literal. A cache variable `PSX_VERSION` overrides it
for releases; CMake strips one leading `v` and rejects characters outside
`[0-9A-Za-z.+-]`, so the workflow passes `github.ref_name` unchanged and both
jobs agree. With no override the value is `${PROJECT_VERSION}-dev`, which names
a development build without claiming a release.

The value is a compile-time literal: no arena, no allocation, no lifetime
concern. The generated include directory is attached to `psx_host`, which both
frontends already link.

### 6. `--version` exits before the settings file is touched

`psx` currently loads `psx.ini` before parsing arguments
([main.cpp:465](D:\source\psx\src\app\main.cpp:465)). A small
`options_version_requested(argc, argv)` scan runs immediately after logging
initialization and before `settings_load`, prints `psx <version>`, and returns
0. `psx_cli` calls the same helper at its start. `options_parse` still lists
`--version` in `--help`, but the normal path never reaches it with the flag
already handled.

### 7. Window title

`frontend_create` and `frontend_set_title` currently build `psx | <title>` or
`psx`. Both are changed to compose `psx <version> | <title>` and
`psx <version>` from the `PSX_VERSION` literal with `str_concat` (compile-time
literal prefix, no formatting). The stats readout already appends to
`base_title`, so it keeps working; returning to the launcher calls
`frontend_set_title` with an empty title and restores `psx <version>`.

### 8. Test gate runs the ROM suites that need no BIOS

`actions/checkout` uses `submodules: recursive` (the submodules are configured
`shallow = true`) so the PeterLemon CPU suite and the GPU golden-image suite
run; the BIOS-dependent tests are not registered because `roms/*.BIN` is
absent. The job runs `ctest --test-dir out/build/<preset> -R psx
--output-on-failure`. Initializing two shallow submodules costs roughly a
minute and buys the primary CPU regression suite at release time.

### 9. Dependency cache

`actions/cache` covers the CPM source directory (`<workspace>/.cache/cpm`),
keyed on the runner OS plus `hashFiles('externals/CMakeLists.txt')`, with no
broad `restore-keys` that could mix revisions. A hit skips the SDL3, imgui,
spdlog, and asmjit clones.

### 10. Build time budget

Cold, with 4-core hosted runners, the expectation is:

| Stage | Windows | Linux |
| --- | --- | --- |
| checkout + submodules + apt | 1-2 min | 1-2 min |
| configure + dependency fetch | 2-3 min | 1-2 min |
| build (SDL3, imgui, emulator, tests, LTO link) | 6-9 min | 4-6 min |
| `ctest -R psx` | 1 min | 1 min |

That is about 10-14 minutes cold and 7-10 with a warm dependency cache. The LTO
pass stays: it is part of the shipped Release configuration. If the measured
time exceeds the budget, the levers in order are: cache the submodule
directories, build only `psx`, `psx_cli`, and the test targets, and add
`sccache`. A task records the first real run's timings.

Measured on the first real release runs (Windows Server 2025 and Ubuntu 26.04
hosted runners, dependency cache warm): about 5 minutes for the Windows job,
3 minutes for the Linux job, and 11 seconds to publish. That is well inside
the budget, so none of the levers above are needed yet.

## Risks / Trade-offs

- **Linux baseline moves forward** → Building on `ubuntu-26.04` requires glibc
  from 26.04. Documented in the release notes; a container build is the escape
  hatch if older distributions matter.
- **SDL3 X11/Wayland headers change between releases** → The workflow installs
  the X11, Wayland, and ALSA `-dev` packages explicitly instead of relying on
  the image. Both SDL video backends stay enabled, so the same archive runs in
  an X11 session and in a Wayland session.
- **Third-party action supply chain** → `ilammy/msvc-dev-cmd` is pinned to a
  commit SHA; no other third-party action is used beyond `actions/*`.
- **Runner image drift** → Runner labels are pinned; the workflow logs compiler
  and CMake versions so a surprise is diagnosable.
- **A release tag reuses a version** → The publish step fails if the release
  already exists, rather than silently appending assets.
- **PeterLemon upstream license is undetected** → The ROMs stay in the
  submodule and are never redistributed; only test results ship.
- **A failed publish leaves uploaded artifacts** → Artifacts expire with the
  run; the release is only created after both builds and checksums succeed.

## Migration Plan

Additive: no migration. Rollback is deleting the workflow; the install rules
and `--version` remain harmless.

## Open Questions

None blocking. The initial `PROJECT_VERSION` (`0.1.0`) is a placeholder until
the first tag exists.
