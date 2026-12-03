# Tasks

## 1. Version metadata

- [x] 1.1 Add `VERSION 0.1.0` to `project()`, a `PSX_VERSION` cache variable that strips one leading `v` and rejects characters outside `[0-9A-Za-z.+-]`, and `src/version.h.in` rendered to `<build>/generated/psx/version.h`; attach the generated include directory to `psx_host`. Verify: configuring `x64-windows` writes `version.h` with `PSX_VERSION "0.1.0-dev"`, and configuring with `-DPSX_VERSION=v9.9.9` writes `"9.9.9"`.
- [x] 1.2 Confirm the generated header is usable from the host layer: build `psx_cli` with the `x64-windows` preset.

## 2. Version reporting

- [x] 2.1 Add the `--version` scan to `psx` before `settings_load` and to `psx_cli` before its option parse; both print one `psx <version>` line and exit 0. Verify: `psx --version` and `psx_cli --version` print the same value, and running `psx --version` in a directory with `psx.ini` leaves the file's bytes unchanged.
- [x] 2.2 List `--version` in the shared usage text. Verify: `psx --help` and `psx_cli --help` both name it.
- [x] 2.3 Register `psx_cli_version` and (when SDL is enabled) `psx_app_version` CTest cases in `src/CMakeLists.txt`. Verify: `ctest --test-dir out/build/x64-windows -R version --output-on-failure` passes.

## 3. Window title

- [x] 3.1 Compose the frontend titles from the version literal: `psx <version>` in the launcher and `psx <version> | <game title>` while running, keeping the stats readout appended to the base title. Verify: `psx` opens with the launcher title carrying `0.1.0-dev`, a disc boot prefixes the game title with it, enabling stats appends the frame numbers, and Return to Launcher restores the plain version title.

## 4. Portable package

- [x] 4.1 Write `README.md` covering build commands, running the launcher and CLI, the "supplies their own BIOS" requirement with the expected 512 KiB size, and the package layout.
- [x] 4.2 Add `LICENSES/` with the texts for SDL3, Dear ImGui, spdlog, asmjit, stb, and the Inter font (reuse `externals/fonts/OFL.txt`). Verify: every component listed in the release-package spec has a file, and the OSI/upstream names match the vendored sources.
- [x] 4.3 Add `install()` rules for `psx`, `psx_cli`, `fonts/`, `README.md`, and `LICENSES/`. Verify: `cmake --install out/build/x64-windows --prefix <temp> --component psx-release` produces exactly those paths and no test, benchmark, debug-client, PDB, `psx.ini`, or log file.
- [x] 4.4 Set `CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded` in the `x64-windows` preset. Verify: `dumpbin /DEPENDENTS out/build/x64-windows/bin/psx.exe` lists neither `VCRUNTIME140.dll` nor `MSVCP140.dll`, and `psx.exe` still starts.
- [x] 4.5 Document the local packaging command in `README.md` (`cmake --install` into a staging directory, then archive it) and confirm the documented command reproduces the same file list as 4.3.
- [x] 4.6 Add `UNLICENSE` at the repository root, install it beside the README, and reference it from `README.md`. Verify: the install stage contains `UNLICENSE` and the archive listing shows it next to `README.md`.

## 5. Release workflow: build

- [x] 5.1 Add `.github/workflows/release.yml` with `v*` tag and `workflow_dispatch` triggers, `contents: read` on the build job, and a `release` concurrency group that does not cancel in progress.
- [x] 5.2 Implement the Windows job: checkout with submodules, pinned `ilammy/msvc-dev-cmd`, `cmake --preset x64-windows`, build `psx_cli psx psx_test psx_test_cpu psx_test_peterlemon psx_test_gpu psx_test_spu`, then `ctest -R psx`. Verify: a dispatched run builds and the PeterLemon and GPU suites execute while BIOS suites are absent from the test list.
- [x] 5.3 Implement the Linux job on `ubuntu-26.04`: install the X11, Wayland, and ALSA build headers, configure with the `x64-linux` preset, run the same build and test targets with `x64-linux-rel`. Verify: a dispatched run configures SDL3 with both the X11 and Wayland backends without missing headers and the suite passes.
- [x] 5.4 Cache `<workspace>/.cache/cpm` keyed on runner OS plus `hashFiles('externals/CMakeLists.txt')`. Verify: the second dispatched run reports a cache hit and does not clone the packages.
- [x] 5.5 Stage each platform with `cmake --install` into `psx-<version>-<platform>-x64`, archive with `cmake -E tar`, and upload with `actions/upload-artifact`. Verify: a dispatched run exposes two archives whose contents match 4.3.

## 6. Release workflow: publish

- [ ] 6.1 Add the `publish` job for tag pushes only: download both artifacts, write `SHA256SUMS.txt` with `sha256sum`, create the release with `gh release create --generate-notes`, and fail instead of mutating an existing release. Verify: a tag push produces a published release with both archives and the checksum file.
- [ ] 6.2 Put the glibc baseline in the release notes body. Verify: the published release names Ubuntu 26.04 as the Linux minimum.
- [ ] 6.3 Rehearse with a throwaway tag `v0.0.0-test`, confirm the three assets and matching checksums, then delete the test release and tag. Verify: `sha256sum -c SHA256SUMS.txt` succeeds on the downloaded files.

## 7. Integration checks

- [ ] 7.1 Unpack the Windows archive on a machine without the Visual C++ redistributable and confirm the launcher opens, `psx_cli --help` runs, and `fonts/` is found.
- [ ] 7.2 Unpack the Linux archive on Ubuntu 26.04 and confirm `./psx --version` prints the archive version and `./psx_cli --help` runs headless.
- [ ] 7.3 Record the first cold and warm run times in the release workflow's job summary and compare them with the design's budget; if they exceed it, apply the documented levers (submodule cache, reduced target list, sccache) and re-measure.

## Workflow follow-up

- Archive the change after the release pipeline has produced one real release and the specs match the implemented behavior.
