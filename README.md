# psx

A high-level PlayStation 1 emulator in C++23. `psx` is the windowed application
with a launcher, and `psx_cli` is the headless emulator.

## Building

Dependencies (SDL3, Dear ImGui, spdlog, asmjit, stb) are fetched at configure
time through CPM and cached in `.cache/cpm`.

### Windows

The presets call `cl.exe` directly, so run them from a Visual Studio developer
prompt. CMake 3.24+, Ninja, and the MSVC C++ toolset are required.

```sh
cmake --preset x64-windows
cmake --build --preset x64-windows-rel --target psx psx_cli
```

### Linux

clang, Ninja, and the X11/ALSA development headers are required.

```sh
cmake --preset x64-linux
cmake --build --preset x64-linux-rel --target psx psx_cli
```

### Tests

```sh
ctest --test-dir out/build/x64-windows -R psx --output-on-failure
./out/build/x64-windows/bin/psx_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt
```

The ROM-based suites need the shallow submodules under `roms/tests/`. Suites
that boot the BIOS are only registered when `roms/SCPH1001.BIN` exists.

## Running

### A BIOS image is required

psx does not ship a PlayStation BIOS. Disc boot and the BIOS-backed test
runners need a 512 KiB image of your own, for example `SCPH1001.BIN` or
`SCPH-102B.BIN`. A file that is not exactly 512 KiB is rejected.

Without arguments the windowed application opens its launcher; choose a BIOS
and a disc or PS-EXE there and press Boot. The headless emulator takes the BIOS
as a positional argument:

```sh
psx_cli SCPH1001.BIN --cd game.cue
psx_cli SCPH1001.BIN --exe program.exe
```

The application stores its settings in `psx.ini` beside the executable, so a
release archive can be unpacked anywhere writable. Useful flags are listed by
`psx --help` and `psx_cli --help`; `psx --version` and `psx_cli --version`
print the build version, which the window title also shows.

## Release archive

A release archive is portable: unpack it and run the binaries. It contains:

```text
psx-0.1.0-windows-x64/
  psx.exe
  psx_cli.exe
  fonts/Inter-Regular.ttf
  fonts/Inter-SemiBold.ttf
  README.md
  UNLICENSE
  LICENSES/
```

The Windows binaries are built with the static MSVC CRT and need no Visual C++
redistributable. The Linux archive (tar.gz) carries `psx` and `psx_cli`
instead, runs under X11 and Wayland, and is built on Ubuntu 26.04, so it needs
a distribution with an equal or newer glibc.

## Releasing

A release is a version tag. Pushing one builds, tests, and publishes the
portable archives with checksums:

```sh
git tag -a v0.1.0 -m "psx 0.1.0"
git push origin v0.1.0
```

The tag becomes the build version, so `psx --version` prints `0.1.0` and the
archives are named `psx-0.1.0-windows-x64.zip` and
`psx-0.1.0-linux-x64.tar.gz`. The workflow creates the GitHub Release from the
tag. A manual `workflow_dispatch` run instead builds `psx-dev-...` preview
artifacts and does not publish; use it to check the pipeline, not to release.

## Packaging locally

A release build reports the version passed at configure time:

```sh
cmake --preset x64-windows -DPSX_VERSION=0.1.0
cmake --build --preset x64-windows-rel --target psx psx_cli
```

Stage and compress it from the build directory:

```sh
cmake --install out/build/x64-windows --prefix out/stage/psx-0.1.0-windows-x64 --component psx-release
cd out/stage
cmake -E tar cf ../../psx-0.1.0-windows-x64.zip --format=zip psx-0.1.0-windows-x64
```

The install rules decide what ships; tests, the benchmark, the debug client,
`psx.ini`, and build intermediates are never installed.

## License

psx is released into the public domain under the [Unlicense](UNLICENSE).
Third-party code and fonts keep their own licenses.

## Third-party code

The binaries link SDL3, Dear ImGui, spdlog, asmjit, and stb, and the shell uses
the Inter font. The license texts for everything redistributed in a release
archive live in [LICENSES](LICENSES).
