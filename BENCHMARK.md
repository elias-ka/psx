# Benchmark

`psx_bench` is the documented headless workload for the interpreter throughput
contract in `openspec/specs/platform/build-config/spec.md`. It loads a
self-contained PS-EXE, runs a fixed emulated-cycle budget, and reports the rate.

## Baseline (phase 0, precise `machine_step` path)

Workload: `roms/tests/PeterLemon-PSX/CPUTest/CPU/ADDU/CPUADDU.exe`
Budget: 8,000,000 emulated cycles

```sh
cmake --build --preset x64-windows-rel --target psx_bench
./out/build/x64-windows/bin/psx_bench.exe --cycles 8000000
```

Reference machine (AMD Ryzen 7 4800U):

- elapsed: 0.276 s
- rate: 28,952,013 cycles/s

The `--profile` mode adds five wall-clock reads per `machine_step`, so its
throughput is not comparable to the plain run. It is for the share breakdown
only:

```sh
./out/build/x64-windows/bin/psx_bench.exe --cycles 8000000 --profile
```

- cpu: 22.1%
- timers: 22.0%
- gpu: 18.6%
- other devices: 37.4%

The timer share confirms that the per-cycle timer tick loop is a first-order
cost, not just the per-instruction device fan-out. It remains a follow-up after
the scheduler and block cache land.

## Phase 1: scheduled loop with the precise CPU

The scheduled path still calls `cpu_step` for every instruction; it only
services devices at their deadlines. This isolates the device fan-out gain.

```sh
./out/build/x64-windows/bin/psx_bench.exe --cycles 8000000 --path both
```

Reference machine:

- precise: 0.326 s, 24,503,183 cycles/s
- scheduled: 0.155 s, 51,572,544 cycles/s
- ratio: 2.10x

The earlier 28.95M cycles/s baseline was a separate run; the `--path both` run
is the like-for-like comparison used from here on.

## Block path with load-delay specialization (final)

The scheduled path now executes cached RAM blocks and specializes loads whose
delay slot does not read the destination.

```sh
./out/build/x64-windows/bin/psx_bench.exe --cycles 8000000 --path both
```

Reference machine (representative run; the ratio varies with host load):

- precise: 0.324 s, 24,667,931 cycles/s
- scheduled block path: 0.139 s, 57,384,775 cycles/s
- ratio: 2.33x (observed 2.3-2.6x across runs)

The block cache's incremental gain over the same scheduler with the
single-step CPU (`--path nocache`) is:

```sh
./out/build/x64-windows/bin/psx_bench.exe --cycles 8000000 --path nocache
```

- nocache: 0.176 s, 45,493,991 cycles/s
- block path: 57,384,775 cycles/s
- block gain: 1.26x over the scheduled single-step path (observed 1.2-1.3x)

The acceptance floor is 1.25x scheduled-to-precise; the measured ratio is
2.64x. Rates vary by a few percent with host frequency and background load, so
the ratio is the meaningful number.

## Reproducing

```sh
cmake --build --preset x64-windows-rel --target psx_bench
./out/build/x64-windows/bin/psx_bench.exe --cycles 8000000 --path both
./out/build/x64-windows/bin/psx_bench.exe --cycles 8000000 --path nocache
```

Workload: `roms/tests/PeterLemon-PSX/CPUTest/CPU/ADDU/CPUADDU.exe`. It is a
self-contained PS-EXE, so the benchmark needs no BIOS or disc image.

## Paired interpreter comparison

Host frequency and background load move the scheduled rate by more than the
change under test, so compare an interleaved baseline and candidate binary from
the same session. Save the pre-change binary before rebuilding:

```sh
mkdir -p out/bench-baseline
cp out/build/x64-windows/bin/psx_bench.exe out/bench-baseline/psx_bench.exe
```

After rebuilding the candidate, run at least five alternating pairs:

```sh
python tools/bench_interpreter_pairs.py \
  --baseline out/bench-baseline/psx_bench.exe \
  --candidate out/build/x64-windows/bin/psx_bench.exe \
  --pairs 5
```

The tool runs the documented ALU workload with `--path all --cycles 20000000`,
reports the median and min/max for each binary, and fails below a 1.10x median
ratio by default. `--min-ratio` lowers or raises the gate for experiments.

The specialized interpreter measured 89,558,599 cycles/s against a 79,278,303
cycles/s baseline over 21 alternating pairs: **1.130x**, with candidate runs
between 78,585,101 and 94,129,991 cycles/s. The same candidate ran the 3,000
field Crash workload at 473.5 fields/s and about 595M execution-core cycles/s,
against 468.6 fields/s and about 600M cycles/s for the baseline binary. The
interpreter gain is inside game-host noise because the block tier is only about
0.2% of the frame.

## Clean build timing

Compile-time measurements use a clean Release build of the `psx` target from a
developer prompt:

```sh
cmake --build --preset x64-windows-rel --target psx --clean-first
```

Run it three times before and three times after the change and compare the
medians; the change budget is at most 1.10x the pre-change median.
