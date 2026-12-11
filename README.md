# SlopStation

A high-level PlayStation 1 emulator in C++23. `slopstation` is the windowed application
with a launcher, and `slopstation_cli` is the headless emulator.

## Building

Dependencies (SDL3, Dear ImGui, spdlog, asmjit, stb) are fetched at configure
time through CPM and cached in `.cache/cpm`.

### Windows

The presets call `cl.exe` directly, so run them from a Visual Studio developer
prompt. CMake 3.24+, Ninja, and the MSVC C++ toolset are required.

```sh
cmake --preset x64-windows
cmake --build --preset x64-windows-rel --target slopstation slopstation_cli
```

### Linux

clang, Ninja, and the X11/ALSA development headers are required.

```sh
cmake --preset x64-linux
cmake --build --preset x64-linux-rel --target slopstation slopstation_cli
```

### Tests

```sh
ctest --test-dir out/build/x64-windows -R slopstation --output-on-failure
./out/build/x64-windows/bin/slopstation_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt
```

The ROM-based suites need the shallow submodules under `roms/tests/`. Suites
that boot the BIOS are only registered when `roms/SCPH1001.BIN` exists.

## Running

### A BIOS image is required

slopstation does not ship a PlayStation BIOS. Disc boot and the BIOS-backed test
runners need a 512 KiB image of your own, for example `SCPH1001.BIN` or
`SCPH-102B.BIN`. A file that is not exactly 512 KiB is rejected.

Without arguments the windowed application opens its launcher; choose a BIOS
and a disc or PS-EXE there and press Boot. The headless emulator takes the BIOS
as a positional argument:

```sh
slopstation_cli SCPH1001.BIN --cd game.cue
slopstation_cli SCPH1001.BIN --exe program.exe
```

The application stores its settings in `slopstation.ini` beside the executable, so a
release archive can be unpacked anywhere writable. Useful flags are listed by
`slopstation --help` and `slopstation_cli --help`; `slopstation --version` and `slopstation_cli --version`
print the build version, which the window title also shows.

## Release archive

A release archive is portable: unpack it and run the binaries. It contains:

```text
slopstation-0.1.0-windows-x64/
  slopstation.exe
  slopstation_cli.exe
  fonts/Inter-Regular.ttf
  fonts/Inter-SemiBold.ttf
  README.md
  UNLICENSE
  LICENSES/
```

The Windows binaries are built with the static MSVC CRT and need no Visual C++
redistributable. The Linux archive (tar.gz) carries `slopstation` and `slopstation_cli`
instead, runs under X11 and Wayland, and is built on Ubuntu 26.04, so it needs
a distribution with an equal or newer glibc.

## Releasing

A release is a version tag. Pushing one builds, tests, and publishes the
portable archives with checksums:

```sh
git tag -a v0.1.0 -m "slopstation 0.1.0"
git push origin v0.1.0
```

The tag becomes the build version, so `slopstation --version` prints `0.1.0` and the
archives are named `slopstation-0.1.0-windows-x64.zip` and
`slopstation-0.1.0-linux-x64.tar.gz`. The workflow creates the GitHub Release from the
tag. A manual `workflow_dispatch` run instead builds `slopstation-dev-...` preview
artifacts and does not publish; use it to check the pipeline, not to release.

## Packaging locally

A release build reports the version passed at configure time:

```sh
cmake --preset x64-windows -DSLOPSTATION_VERSION=0.1.0
cmake --build --preset x64-windows-rel --target slopstation slopstation_cli
```

Stage and compress it from the build directory:

```sh
cmake --install out/build/x64-windows --prefix out/stage/slopstation-0.1.0-windows-x64 --component slopstation-release
cd out/stage
cmake -E tar cf ../../slopstation-0.1.0-windows-x64.zip --format=zip slopstation-0.1.0-windows-x64
```

The install rules decide what ships; tests, the benchmark, the debug client,
`slopstation.ini`, and build intermediates are never installed.

## License

slopstation is released into the public domain under the [Unlicense](UNLICENSE).
Third-party code and fonts keep their own licenses.

## Third-party code

The binaries link SDL3, Dear ImGui, spdlog, asmjit, and stb, and the shell uses
the Inter font. The license texts for everything redistributed in a release
archive live in [LICENSES](LICENSES).
