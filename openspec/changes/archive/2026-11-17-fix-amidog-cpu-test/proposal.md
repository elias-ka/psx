# Proposal

## Why

`roms/tests/amidog/psxtest_cpu/psxtest_cpu.exe` is the first hardware-conformance
ROM in the tree that expects a real PS1 kernel, and `psx2 --exe` shows only a
black window for it. The interactive frontend loads PS-EXEs into zeroed RAM with
no BIOS, so the ROM's first kernel call vectors to `0x80000080`, which holds
zeros; the CPU NOP-slides forever and the GPU display is never enabled.

Running the same ROM through the existing BIOS sideload path in
`psx2_test_cpu` proves the ROM works and exposes real CPU defects: 53 failing
tests in the LOG/MEM/BRA/JMP/EXC/MEM DLY groups before the log buffer overflows.
The ROM cannot currently be used as a CPU regression because the harness scans
the whole TTY buffer after every instruction (quadratic, ~50x slowdown), caps
output at 64 KiB, and only recognizes the JaCzekanski `Done.` completion marker.

## What Changes

- **Frontend sideload**: when a BIOS image and a PS-EXE are both supplied,
  `psx2` boots the BIOS to the PS-EXE sideload hook (`0x80030000`) and then
  loads the EXE, in both windowed and headless modes. The existing no-BIOS
  `--exe` path stays for self-contained ROMs such as the PeterLemon suite.
- **Branch decode and link semantics**: decode every `opcode 01h` encoding
  instead of only `rt` 0/1/10h/11h, select the condition with `rt` bit 0, link
  when `(rt & 1Eh) == 10h`, link even when the branch is not taken, and compare
  against `rs`'s value *before* linking.
- **Load delay**: a later instruction that writes the same register cancels the
  pending load's writeback, so a second load in the delay slot does not let the
  first load's value become visible.
- **Exception entry**: stack the SR current/previous/old mode bits as a 6-bit
  `mode_bits <<= 2`, so `IEo/KUo` are dropped instead of preserved.
- **COP0 PRID**: read back the documented `00000002h` processor revision.
- **CPU harness**: per-test completion marker, incremental TTY matching instead
  of a full-buffer scan per instruction, and a manifest entry for the amidog CPU
  test so "everything passes" is a repeatable check.
- **Out of scope**: HLE BIOS or kernel reimplementation, CD-ROM/memory-card/kernel
  protocol emulation, cycle-accurate timing, the frozen v1 emulator, and GPU
  changes unless the ROM exposes a display defect that cannot be explained by the
  CPU fixes.

## Capabilities

### New Capabilities

- `emulator/sideload`: PS-EXE sideloading through a booted BIOS, including the
  bios-to-hook boot and when the interactive frontend may use it.

### Modified Capabilities

- `emulator/cpu`: `opcode 01h` branch family decode and link behavior, delayed
  load writeback cancellation, exception SR mode stacking, COP0 PRID.
- `testing/cpu-harness`: per-test completion markers, output capture that does
  not rescan the whole buffer per instruction, and coverage of a
  BIOS-dependent hardware test ROM.

## Impact

- `src/v2/main.cpp` — CLI load path, boot-then-sideload in windowed/headless loops.
- `src/v2/frontend_sdl.*` — only if the boot phase needs presentation plumbing.
- `src/v2/cpu.cpp`, `src/v2/cpu.h` — branch, load-delay, exception, PRID changes.
  Behavior defined by `ps1_docs/cpu/cpuspecifications.md` (branch and link
  notes, load-delay caution, SR mode bits, PRID).
- `src/v2/test_harness.*`, `src/v2/tty.*` — completion marker and matching.
- `src/v2/cpu_test_runner.cpp`, `src/v2/CMakeLists.txt` — manifest wiring.
- `roms/tests/` — new amidog manifest and expected output, guarded like the
  existing `add_test` entries because the EXE is a local ROM.
