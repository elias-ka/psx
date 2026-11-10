# Tasks

## 1. Test assets

- [x] 1.1 Add `roms/tests/README.md` documenting both submodule URLs, licenses, shallow-clone behavior, and how to populate the CPU test binaries; verify `git submodule status` lists both paths and the documented commands resolve
- [x] 1.2 Add a CPU test manifest mapping test names to PS-EXE paths and expected `psx.log` files; verify the harness reports a missing binary or log for each incomplete entry

## 2. Machine and arenas

- [x] 2.1 Add `src/v2/machine.h/.cpp` with the `Machine` struct allocated from the persistent arena and a separate frame scratch arena; verify a unit test checks state pointers, arena positions, and zero scratch at frame start
- [x] 2.2 Implement `machine_reset` so CPU, bus, and device state return to power-on values without reallocating; verify a test mutates state, resets, and observes reset values with unchanged arena capacity
- [x] 2.3 Add the machine module to `psx2_base` and `psx2_test`; verify the build succeeds and the machine tests pass through CTest

## 3. Hybrid bus

- [x] 3.1 Implement KUSEG/KSEG normalization and direct RAM, BIOS, and scratchpad paths; verify reads and writes through aliases reach the same storage at 8, 16, and 32 bits
- [x] 3.2 Implement the I/O region table and width-aware handlers; verify a fake device receives the requested offset and width for each access
- [x] 3.3 Implement RAM and BIOS mirror configuration; verify the default RAM mirror and the enabled BIOS mirror scenarios
- [x] 3.4 Implement the write queue and partial-word MMIO rules; verify tests derived from `ps1_docs/system/memorymap.md` and `ps1_docs/system/partialwordwrites.md`
- [x] 3.5 Implement bus errors for unmapped reads and writes; verify both directions report a bus error and do not fabricate data
- [x] 3.6 Add bus unit tests to `psx2_test`; verify CTest covers aliases, widths, mirrors, write queue, MMIO, and bus errors

## 4. CPU core

- [x] 4.1 Add `src/v2/cpu.h/.cpp` with the `Cpu` state struct, reset behavior, and a one-instruction step; verify reset values and that one step retires exactly one instruction
- [x] 4.2 Implement MIPS I integer opcodes with explicit branch and load delay; verify representative arithmetic, logic, shift, multiply/divide, branch, and load-delay tests
- [x] 4.3 Implement COP0 exceptions, interrupt entry, and cache isolation; verify syscall, overflow, address-error, coprocessor-unusable, interrupt, and isolated-store tests
- [x] 4.4 Implement width-specific and unaligned load/store semantics through the bus; verify LB/LBU/LH/LHU/LW/SB/SH/SW and LWL/LWR/SWL/SWR tests
- [x] 4.5 Add CPU unit tests to `psx2_test`; verify the CPU suite passes through CTest

## 5. BIOS/TTY harness

- [x] 5.1 Implement PS-EXE header parsing and loading; verify valid EXEs set load address, entry point, GP, and SP, and invalid headers fail clearly
- [x] 5.2 Implement BIOS boot to the PS-EXE sideload hook and TTY character capture; verify a local known-good BIOS reaches the hook and TTY lines are recorded
- [x] 5.3 Implement expected-log parsing and pass/fail comparison; verify synthetic pass, failure, and missing-line cases
- [x] 5.4 Implement the multi-test runner with instruction budget, timeout, and aggregate exit status; verify it runs named tests and returns nonzero when any test fails or times out
- [x] 5.5 Add a `psx2_test_cpu` target and document the BIOS/test-binary setup in `roms/tests/README.md`; verify the documented command runs the CPU harness

## 6. Integration

- [x] 6.1 Run the selected JaCzekanski CPU tests end-to-end with a local BIOS image and record the BIOS version; verify the summary reports pass/fail per test
- [x] 6.2 Run the full `x64-windows-rel` build for `psx2`, `psx2_test`, and `psx2_test_cpu`, run CTest, and confirm the frozen `psx` target still builds
- [x] 6.3 Run `openspec validate --all` and confirm this change and all specs pass

## Workflow follow-up

- Archive this change after review so the four capabilities become main specs.
- Confirm `openspec/specs/emulator/{machine,bus,cpu}` and `openspec/specs/testing/cpu-harness` exist after archive.
- Start the next change for GPU/visual test support only after the CPU harness is green.
