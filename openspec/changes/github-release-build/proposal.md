# Proposal

## Why

psx has a working Release configuration but no way to hand someone a running
binary. Artifacts exist only in the developer's build tree, `psx.exe` depends on
the Visual C++ redistributable, the binaries cannot say which version they are,
and nothing builds or tests the project on push. Every release is manual,
irreproducible, and only the author can produce one.

## What Changes

- Add a tag-triggered GitHub Actions workflow that builds Windows and Linux
  Release artifacts on `windows-latest` and `ubuntu-26.04`, runs the emulator
  test suite, and publishes portable archives to a GitHub Release. Manual
  dispatch runs the same pipeline without publishing.
- Package portable archives through CMake install rules instead of a
  hand-maintained file list: a Windows zip with `psx.exe`, `psx_cli.exe`, and
  `fonts/`; a Linux tar.gz with `psx`, `psx_cli`, and `fonts/`.
- Build the packaged Windows binaries with the static MSVC CRT
  (`MultiThreaded`) so the archive runs without a redistributable install.
- Give the binaries a version identity: a `project(psx VERSION ...)` value, a
  generated version header, a build-time `PSX_VERSION` override so a release
  build reports its git tag, `--version` on `psx` and `psx_cli`, and the
  version in the window title (`psx <version>` in the launcher,
  `psx <version> | <game>` while a game runs).
- Add a repository `README.md` (build, run, and the "bring your own BIOS"
  requirement) and ship third-party license notices inside each archive.

**BREAKING**: none. The archives are new; the binaries keep their names and
arguments, and `--version` is additive.

## Capabilities

### New Capabilities

- `platform/release-package`: what a released archive contains, how it is
  staged from the build tree, and what it guarantees a user can do after
  unpacking it (run without an installer or a redistributable, find the bundled
  fonts, read the BIOS requirement and third-party licenses).
- `platform/ci-release`: how a git tag produces those archives on GitHub
  Actions: the runner matrix, the build and test gate, the dependency cache,
  the artifact naming, and the release publication step.

### Modified Capabilities

- `platform/host-cli`: adds version reporting. `psx` and `psx_cli` gain a
  `--version` option that prints the version they were built from and exits
  zero, alongside the existing `--help` contract.
- `platform/app-shell`: the launcher title changes from `psx` to `psx
  <version>`, and the running title carries the same version before the game
  name. The frame-rate readout keeps its place after the title.

## Impact

- New: `.github/workflows/release.yml`, `README.md`, and the third-party
  license notices shipped in the archives.
- Modified: `CMakeLists.txt` (project version, release CRT selection, install
  rules), `CMakePresets.json` (a packaging/build preset the workflow can call),
  `src/CMakeLists.txt` (generated version header and install targets),
  `src/platform/options.*`, both frontends (`--version`), and
  `src/app/frontend_sdl.cpp` (version in the window title).
- Not affected: emulator hardware behavior, `psx_core`, and any documented
  `ps1_docs/` subsystem. This change is host tooling and packaging only, so no
  hardware reference page applies.
- Out of scope: macOS and ARM64 artifacts, MSI/MSIX/NSIS installers, code
  signing, auto-update, nightly builds, and choosing a license for the project
  itself (the archive carries third-party notices only).
