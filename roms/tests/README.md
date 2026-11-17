# CPU test assets

These test ROMs are external references for emulator bring-up. They are stored as
shallow git submodules; the emulator repository does not vendor BIOS images or
prebuilt test binaries.

## Submodules

| Path | Upstream | License |
| --- | --- | --- |
| `JaCzekanski-ps1-tests` | <https://github.com/JaCzekanski/ps1-tests> | MIT |
| `PeterLemon-PSX` | <https://github.com/PeterLemon/PSX> | No SPDX license detected in upstream metadata; check upstream before redistribution |

The submodules are configured with `shallow = true`. Fresh clones:

```sh
git clone --recurse-submodules --shallow-submodules <repo>
# or, in an existing clone:
git submodule update --init --recursive --depth 1
```

## PeterLemon CPU tests

`PeterLemon-PSX/CPUTest/CPU` is the primary CPU regression suite. The tests are
bare-metal PS-EXEs and draw PASS/FAIL into VRAM through GPU commands. They do
not use the BIOS or TTY.

The emulator’s minimal GPU/VRAM path renders the font blits used by these tests,
and the runner scans the PASS/FAIL column in VRAM.

```sh
psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt
```

Optional arguments:

```text
--budget <instructions>   override the per-test instruction budget
<test>...                 run only the named tests
```

Verified result:

```text
summary: 29 ran, 29 passed, 0 failed
```

## JaCzekanski TTY tests

`JaCzekanski-ps1-tests` provides BIOS/TTY tests. Its CPU tests live under:

```text
JaCzekanski-ps1-tests/cpu/
  access-time
  code-in-io
  cop
  io-access-bitwidth
```

The repository contains sources and Makefiles, not prebuilt PS-EXE files. The
TTY harness reads `roms/tests/cpu_tests.txt` and expects the referenced binaries
under `roms/tests/bin/`. Populate that directory from the upstream release
assets or build the tests with psn00bsdk.

Expected TTY output is the `psx.log` file next to each test source, for example:

```text
JaCzekanski-ps1-tests/cpu/cop/psx.log
```

`bin/` is intentionally not committed. The harness reports a missing binary or
expected log for any incomplete manifest entry.

## amidog CPU test

`amidog/psxtest_cpu/psxtest_cpu.exe` is amidog's CPU conformance ROM (1.3). It is
a BIOS-dependent PS-EXE: it reports through the BIOS TTY and draws a result screen
into VRAM. The harness boots the kernel and then sideloads the EXE, the same way
`psx2` does when it is given a BIOS path and `--exe`.

The ROM is not vendored. Put `psxtest_cpu.exe` and `psxtest_cpu.txt` under
`roms/tests/amidog/psxtest_cpu/`.

```sh
psx2_test_cpu --bios /path/to/SCPH1001.BIN --manifest roms/tests/amidog_cpu_tests.txt
```

The expected log forbids any `error` line and uses the ROM's final `Result:` line
as the completion marker. When the ROM and BIOS are present,
`ctest -R psx2` runs it as `psx2_amidog_cpu`.

To watch the result screen:

```sh
psx2 /path/to/SCPH1001.BIN --exe roms/tests/amidog/psxtest_cpu/psxtest_cpu.exe
```

Each test shows three status letters: `X` exception, `F` flags, `V` value. Green
is a pass, red a failure, and brown marks not applicable.

Verified result:

```text
[PSXCPU] PASS
summary: 1 ran, 1 passed, 0 failed
```

## BIOS

The JaCzekanski TTY harness requires a user-provided PlayStation BIOS image. No
BIOS is vendored or distributed here. Pass the BIOS path explicitly.

The PeterLemon runner does not need a BIOS.

## Manifests

`peterlemon_cpu_tests.txt` uses:

```text
name | relative/exe/path
```

`cpu_tests.txt` and `amidog_cpu_tests.txt` use:

```text
name | relative/exe/path | relative/expected/log [| completion marker]
```

Blank lines and lines starting with `#` are ignored. The optional completion
marker defaults to `Done.`.

Expected-log lines are required substrings of the captured output, with these
prefixes:

- `#` starts a comment.
- `%` escapes a required line whose first character would otherwise be a prefix.
- `!` marks text that must not appear anywhere in the capture.

## Running the TTY harness

```sh
psx2_test_cpu --bios /path/to/SCPH1001.BIN --manifest roms/tests/cpu_tests.txt
```

The TTY harness reports missing binaries or expected logs before trying to boot a
test. `access-time` is intentionally excluded until cycle-accurate timing is
modeled. `io-access-bitwidth` is excluded because it depends on device-specific
I/O masks that are outside the CPU-only phase.

Verified TTY result with `SCPH1001.BIN` and the `build-158` release binaries:

```text
[cop] PASS
[code-in-io] PASS
summary: 2 ran, 2 passed, 0 failed
```

## GPU golden-image tests

`PeterLemon-PSX/GPU/16BPP` contains prebuilt, bare-metal PS-EXEs that write GP0
commands directly and ship a reference PNG per test. They need no BIOS, DMA, or
vblank interrupt, so the GPU harness can run them today.

`gpu_tests.txt` uses:

```text
name | relative/exe/path | relative/reference/png [| exact|coverage]
```

The reference images are 320x224 display captures. The harness derives the same
image from VRAM at the active display origin. `exact` compares 5-bit framebuffer
channels. `coverage` compares the drawn-pixel silhouette instead, which is used for
the PeterLemon captures because they are gamma-transformed display images rather
than raw VRAM dumps; their semi-transparency and Gouraud colors do not follow the
documented formulas. Coverage still validates geometry, clipping, texture coverage,
primitive size, and mask behavior. `exact` is used where the reference is raw VRAM
or contains only exact primary colors.

```sh
psx2_test_gpu --manifest roms/tests/gpu_tests.txt
```

Optional arguments:

```text
--budget <instructions>  override the per-test instruction budget
--region x,y,w,h         compare only a rectangle of the reference image
--dump <dir>             write derived and VRAM images for inspection
<test>...                run only the named tests
```

`RenderLine` is excluded because the rasterizer does not implement lines yet. The
24BPP transfer test is excluded because 24-bit display output is not implemented.
The JaCzekanski GPU suite remains deferred: it uses libpsn00b DMA, timers, and
vblank interrupts that psx2 does not emulate yet.

