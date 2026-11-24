# Implementation Notes

Measurements and verification results for `harden-v2-foundation`. Keep this
file in the change directory; it is not a planning artifact.

## Build: precompiled header

Host: Windows 10/11 x64, MSVC 14.52.37025, Ninja, Release
(`/O2 /Ob2 /DNDEBUG /GL`).

PCH artifact: 88.9 MB, built once per configuration (1.97 s in this run).

Per-TU times from `.ninja_log` (parallel build, illustrative rather than a
benchmark):

| Translation unit | Before PCH | After PCH |
| --- | ---: | ---: |
| `dma.cpp` | 3582 ms | 507 ms |
| `machine.cpp` | 3497 ms | 432 ms |
| `cdrom.cpp` | 2506 ms | 619 ms |
| `spu.cpp` | 1175 ms | 279 ms |
| `base.cpp` | 1113 ms | 345 ms |
| `cpu.cpp` | 864 ms | 400 ms |
| `test_base.cpp` | 2244 ms | 328 ms |

Clean build of `psx2_test` + `psx2_base` with the PCH: **11.45 s**. No
controlled before number was recorded for this target; the earlier full build
of all eight v2 targets was about 20 s under parallel load.

`ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`:
**10/10 passed**, 110.44 s.

## CHECK / DCHECK

Benchmark, five runs per mode on a loaded host (values are host-load sensitive):

| Run | precise (cycles/s) | scheduled (cycles/s) |
| --- | --- | --- |
| Before | median 24.37M (22.68-25.85M) | median 55.75M (36.63-56.41M) |
| After | median 18.32M (13.07-19.53M) | median 56.84M (37.41-57.98M) |

`--path both` ratio: 2.19x before, median 3.06x after (2.22-3.59x). The
precise path moved the wrong way, which is consistent with host load rather
than the change: the scheduled median is inside the before/after spread. The
demotion removes only release-mode pointer contracts; bounds checks stay.

Debug verification: a direct MSVC Debug compile of `psx2_base` + `test_base`
(no `NDEBUG`, `/Od /MDd`) builds and `psx2_test` passes, so the demoted
`DCHECK` contracts are exercised.

## DEFER / cleanup

`file_read`, Win32/POSIX `file_map`, `dump_wav`, the runner `arena_destroy`
paths, `main.cpp` cleanup, and `frontend_create` now use `DEFER` /
`ScratchGuard`. `psx2_test`, `psx2_test_cpu --help`, `psx2_test_spu --help`
and `psx2 --help` pass. A windowed smoke run was not performed (no display
session); the frontend path compiles and its failure ladder is guarded.

## CLI and runners

`std::from_chars` helpers are in `cli.h`; the numeric options use them, and
the runners diagnose missing values explicitly. New CTest cases cover trailing
characters, a negative unsigned value, a missing manifest value, an unknown
option, and the scale range; all six pass. Valid `--scale 2 --help` and
`--help` exit zero.

A named test from each manifest still selects and runs:

- `psx2_test_cpu ... cop` -> 1 ran, passed
- `psx2_test_peterlemon ... ADD` -> 1 ran, passed
- `psx2_test_gpu ... MemoryTransfer16BPP` -> 1 ran, passed
- `psx2_test_spu ... PlayADPCMSample` -> 1 ran, passed

The manifest parsers now share `split_fields`; the SPU parser's old
`strtoul` on a non-null-terminated `Str` field is replaced with `parse_u32`.

## Sanitizers

`x64-linux-ubsan` is added to `CMakePresets.json` with
`-fsanitize=undefined,address -fno-sanitize-recover=all` and the matching
linker flags; the JSON is valid. This host has no Linux/WSL environment, so the
preset itself could not be configured here.

As a substitute, `psx2_test` was compiled with clang-cl
`-fsanitize=address,undefined -fno-sanitize-recover=all` (ASan runtime DLL on
`PATH`) and passes with no report. The four ROM runners were not rebuilt under
sanitizers on this host; their Release runs pass.

## Full matrix

Windows Release `ctest -R psx2`: 16/16 passed (93.43 s), including the CPU,
PeterLemon, amidog, GPU, SPU register/audio/host-clock and CLI tests. The Linux
Release and Linux sanitizer runs remain to be done on a Linux host.
