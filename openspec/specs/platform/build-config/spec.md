# platform/build-config Specification

## Purpose

Defines the build contract for the emulator binaries: that a Release
configuration actually enables the optimizer and disables debug invariants, and
that the resulting binary reaches a throughput floor suitable for real-time
emulation.

## Requirements

### Requirement: Release builds enable the optimizer and define NDEBUG

Every Release build of the emulator SHALL compile with an optimization flag and
with `NDEBUG` defined. This SHALL come from the project configuration rather
than from whatever flags happen to be in a build tree's cache.

#### Scenario: Release compile commands are optimized
- **WHEN** the project is configured with the Release preset
- **THEN** every emulator translation unit is compiled with an optimization flag and with `NDEBUG` defined

#### Scenario: A stale cache does not disable optimization
- **WHEN** a build tree whose cache has lost or emptied its `CMAKE_*_FLAGS_RELEASE` values is reconfigured with the preset
- **THEN** every emulator translation unit is still compiled with the Release optimization flag and `NDEBUG`, because both are target properties rather than cache variables

### Requirement: A Release build sustains real-time emulation

A Release build SHALL sustain at least one second of emulated time per second of
wall time on the project's reference machine, measured on the documented
headless workload. The measurement SHALL be reproducible from the CLI.

#### Scenario: Headless throughput meets the floor
- **WHEN** the throughput workload runs on the reference machine with a Release build
- **THEN** the reported rate is at least 34 million emulated cycles per second

#### Scenario: Throughput is reportable
- **WHEN** the audio harness finishes a run
- **THEN** it reports emulated seconds per wall second for the run

### Requirement: A benchmark reports execution-core throughput

The project SHALL provide a CLI-reproducible headless benchmark reporting
emulated cycles per wall second for the precise, scheduled block, and JIT paths.
The scheduled block path SHALL reach at least 75 million cycles per second and
the JIT path at least 350 million on the documented ALU workload. The game
benchmark SHALL report execution-core throughput separately from raster time at
no less than 1.15x the pre-change baseline recorded in the design.

#### Scenario: Benchmark reports throughput

- **WHEN** the benchmark runs the documented workload with a Release build
- **THEN** it reports emulated cycles, wall seconds, and the resulting rate for the precise, scheduled block, and JIT paths

#### Scenario: Block path meets its floor

- **WHEN** the reference machine runs the documented ALU workload through the scheduled block path
- **THEN** the reported rate is at least 75 million emulated cycles per second

#### Scenario: JIT path meets its floor

- **WHEN** the reference machine runs the documented ALU workload through the JIT path
- **THEN** the reported rate is at least 350 million emulated cycles per second

#### Scenario: Game CPU meets its floor

- **WHEN** the reference machine runs the documented game workload with execution-tier attribution
- **THEN** the reported execution-core cycles per wall second are at least 1.15x the pre-change baseline

#### Scenario: Block path meets the ratio floor

- **WHEN** the reference machine runs the documented workload through the scheduled block path and the precise path
- **THEN** the reported scheduled-path rate is at least 1.25 times the precise-path rate

#### Scenario: Measurement is reproducible from the CLI

- **WHEN** a developer runs the documented benchmark command twice on an idle reference machine
- **THEN** both runs report rates within the documented tolerance for the workload

### Requirement: A benchmark reports full-machine field throughput

The headless benchmark SHALL run a documented game workload through the normal
machine and scheduled path and SHALL report fields, milliseconds per field,
fields per second, emulated cycles, and cycles per second. The workload SHALL be
selectable from the CLI with a BIOS, disc or PS-EXE, a field budget, and a
scripted pad input.

#### Scenario: Game workload measured
- **WHEN** the benchmark runs the documented Crash Bandicoot (USA) workload for 9,000 fields
- **THEN** it reports the achieved per-field time and field rate for the whole run

#### Scenario: Baseline is comparable
- **WHEN** two builds run the same workload, field budget, and input script on the reference machine
- **THEN** both reports can be compared directly without external timing tools

### Requirement: Release build sustains the game field floor

A Release build SHALL sustain at least 180 NTSC fields per second on the
documented game workload over 9,000 fields on the reference machine. This is at
least 2.7 times the 60 Hz field rate and is measured with the headless
benchmark.

#### Scenario: Field floor meets the target
- **WHEN** the documented game workload runs on the reference machine with a Release build
- **THEN** the reported average is at least 180 fields per second

#### Scenario: Field floor is reportable
- **WHEN** the game benchmark finishes
- **THEN** it reports milliseconds per field and fields per second for the run

### Requirement: The emulator is built from a core library and peer frontends

The build SHALL produce exactly one emulator implementation. The core library
SHALL link without SDL3. The command-line executable SHALL run headless
without the windowed application, and the windowed application SHALL run
directly without the command line. Neither frontend SHALL start the other.
Every executable SHALL be written to the documented runtime output directory.

#### Scenario: The core links without SDL
- **WHEN** a tool or test executable links only the core library
- **THEN** it builds and runs without an SDL3 dependency

#### Scenario: A headless run needs no window
- **WHEN** the command-line executable runs a game headless
- **THEN** it emulates without opening a window and without the windowed application in its process tree

#### Scenario: A windowed run needs no command line
- **WHEN** the windowed application is started with a disc path
- **THEN** it opens the window and emulates in its own process

#### Scenario: No second emulator is built
- **WHEN** the project is configured and built
- **THEN** it produces only the one emulator and its auxiliary executables

#### Scenario: Executables share one output directory
- **WHEN** any executable target is built
- **THEN** the binary is written to the documented runtime output directory

### Requirement: The emulator executables are named for their role

The windowed application SHALL be built as `slopstation` and the headless command-line
emulator SHALL be built as `slopstation_cli`. Auxiliary executables (tests, benchmark,
debug client) SHALL keep the `slopstation_` prefix.

#### Scenario: The windowed binary is the plain name

- **WHEN** the project is configured with the SDL application enabled and built
- **THEN** the runtime output contains the windowed application as `slopstation` and no binary named `slopstation_sdl`

#### Scenario: The headless binary says what it is

- **WHEN** the project is built
- **THEN** the headless emulator is available as `slopstation_cli` and still runs without a window

#### Scenario: Auxiliary executables keep their names

- **WHEN** the test, benchmark, and debug-client targets are built
- **THEN** they are still named `slopstation_test`, `slopstation_test_cpu`, `slopstation_test_peterlemon`, `slopstation_bench`, and `slopstation_dbg`

#### Scenario: Help names the running program

- **WHEN** either emulator binary is given `--help`
- **THEN** the usage line names that binary and lists only its own options

#### Scenario: The build presets use the new names

- **WHEN** the project is built through the configured presets
- **THEN** the preset target list names `slopstation` and `slopstation_cli` and no longer names `slopstation_sdl`

### Requirement: The build fetches the third-party packages it uses

The build SHALL fetch SDL3, spdlog, and asmjit through the project's package
manager, and SHALL use the vendored stb headers. It SHALL NOT fetch another
formatting or logging package.

#### Scenario: A clean configure fetches the declared packages

- **WHEN** the project is configured with an empty package cache
- **THEN** it fetches SDL3, spdlog, and asmjit and no other formatting or logging package

#### Scenario: Missing SDL disables only the windowed application

- **WHEN** the windowed application is disabled at configure time
- **THEN** the core library, its logging, and the headless command-line executable still build

### Requirement: The benchmark measures interpreter specialization against a paired baseline

The headless benchmark SHALL compare the scheduled block path against an
interleaved pre-change baseline built from the same source tree, on the same
host and in the same session. The reported specialization gain SHALL use the
median of at least five alternating baseline and candidate runs and SHALL
include the observed spread.

#### Scenario: Paired interpreter gain is measured

- **WHEN** the reference machine runs the documented ALU workload through the scheduled block path with alternating baseline and candidate binaries
- **THEN** the reported median candidate rate is at least 1.12 times the median baseline rate

#### Scenario: Measurement records the absolute rate

- **WHEN** the paired measurement finishes
- **THEN** the report includes the absolute candidate and baseline cycles per second, the run count, and the minimum and maximum observed rates

#### Scenario: Existing absolute floor still holds

- **WHEN** the paired measurement finishes
- **THEN** the candidate scheduled-path rate is still at least 75 million emulated cycles per second on the reference machine

### Requirement: Interpreter specialization stays within a compile-time budget

A clean Release rebuild of the emulator core SHALL NOT increase by more than 10
percent, measured as the median of three builds before and after the change on
the same host. The specialized path SHALL add a fixed, bounded number of
template instantiations and SHALL NOT add a template instantiation per opcode.

#### Scenario: Core rebuild time stays bounded

- **WHEN** the emulator core is rebuilt cleanly three times before and three times after the change on the same host
- **THEN** the median post-change rebuild time is at most 1.10 times the median pre-change rebuild time

#### Scenario: Instantiation set is fixed

- **WHEN** the changed translation unit is compiled
- **THEN** it instantiates only the documented load width/sign classes, store width classes, and block-runner variants, with no per-opcode template family

### Requirement: The benchmark measures rasterizer specialization against a paired baseline

The headless `--path raster` benchmark SHALL report textured 4-bit, 8-bit, and
16-bit Mpx/s, Gouraud Mpx/s, and solid-rectangle Mpx/s. Acceptance SHALL use at
least five alternating baseline and candidate runs on the same host and session
and compare medians.

#### Scenario: Textured 4-bit floor

- **WHEN** the paired raster measurement runs the 4-bit textured workload
- **THEN** the candidate median is at least 1.10 times the baseline median

#### Scenario: Textured 8-bit floor

- **WHEN** the paired raster measurement runs the 8-bit textured workload
- **THEN** the candidate median is at least 1.10 times the baseline median

#### Scenario: Textured 16-bit floor

- **WHEN** the paired raster measurement runs the 16-bit textured workload
- **THEN** the candidate median is at least 1.04 times the baseline median

#### Scenario: Other raster workloads do not regress

- **WHEN** the paired raster measurement runs the Gouraud and solid-rectangle workloads
- **THEN** each candidate median is at least 0.95 times its baseline median

#### Scenario: Measurement is reportable

- **WHEN** the raster benchmark finishes
- **THEN** it prints seconds, Mpx/s, and the workload name for every case
