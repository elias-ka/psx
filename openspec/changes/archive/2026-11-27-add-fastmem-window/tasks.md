# Tasks

## 1. Backing store and lifetime

- [x] 1.1 Add the `GuestWindow` struct and the platform reserve, map, protect, and release functions in `win32_base.cpp` and `posix_base.cpp`; verify a reserve and release unit test and the fallback when the API is unavailable
- [x] 1.2 Switch `machine_create` to window-backed RAM, BIOS, and scratch views with the arena fallback; verify `psx --bios roms/SCPH1001.BIN` reaches the BIOS shell and `psx_test` passes with the window on and off
- [x] 1.3 Add `machine_destroy` and call it from the session, benchmark, and test harnesses before `arena_destroy`; verify a stress test that creates and destroys many machines does not accumulate window handles
- [x] 1.4 Add `--fastmem=off|on|auto` and `PSX_BUILD_FASTMEM`; verify configure and build, and `--help`, with the option on and off

## 2. Window layout and bus surface

- [x] 2.1 Map RAM, BIOS, scratch, and guards per the design; verify RAM/KSEG0/KSEG1 aliases, the KUSEG hole, KSEG2, scratch, KSEG1 scratch, and the scratch tail in a window self-test per `ps1_docs/system/memorymap.md`
- [x] 2.2 Add `bus_fastmem_base`, `bus_can_fastmem`, `bus_read_checked`, and `bus_write_checked`; verify the bus tests pass with the LUT and the window
- [x] 2.3 Rebuild the window views from `bus_rebuild_pages` on `DRAM_CTRL` and DEV2 changes; verify the RAM shrink and BIOS mirror scenarios per `ps1_docs/system/memorycontrol.md`
- [x] 2.4 Verify LUT and window coherence for RAM and BIOS writes and reads through both paths, and verify two machines coexist

## 3. JIT direct access and slow stubs

- [x] 3.1 Use `fastmem_base` in `r12` and emit direct RAM and BIOS reads and stores; verify differential JIT state and cycles with fastmem on
- [x] 3.2 Emit fixed patch slots and per-callsite metadata and stubs without clobbering the address register; verify a first I/O fault patches and resumes the same instruction exactly once
- [x] 3.3 Implement slow stubs with checked access, `bus->fault`, `bus->immediate`, `current_pc`, and `r13` cycle handling; verify the differential cycle and exception scenarios
- [x] 3.4 Verify fallback for `--fastmem=off`, a null window, no JIT, and `paranoid`; run the suites in each mode

## 4. Fault handler and generations

- [x] 4.1 Install the VEH or `sigaction` handler with window, thread, host-PC, and nested-fault checks and chain non-window faults; verify an I/O first fault and a non-window fault
- [x] 4.2 Patch through the dual-mapped writable alias; verify no protection change is needed in the handler and that patching works under W^X
- [x] 4.3 Split `map_generation` and `code_generation`, add block lookup checks and revalidation by words; verify a pure flush keeps patches and a mapping change clears them
- [x] 4.4 Add the slow-PC set and emit checked paths for previously faulted guest PCs; verify a flush does not cause a second fault storm on the measured workload

## 5. Validation and measurement

- [x] 5.1 Add memory-map tests for the KUSEG hole, KSEG2, the scratch tail, BIOS write discard, I/O, and unmapped accesses with fastmem on and off; verify `ctest -R psx`
- [x] 5.2 Run the differential JIT fastmem on/off versus `cpu_run_block` and `cpu_step` for full `Cpu` state and cycles; verify every scenario
- [x] 5.3 Run PeterLemon, JaCzekanski, the GPU goldens, SPU, and, manually when available, the SOTN field-6000 capture with fastmem on; verify all pass (the SOTN capture is not present locally; PeterLemon, JaCzekanski, GPU, and SPU pass with JIT and fastmem on)
- [x] 5.4 Measure `psx_bench` fastmem on and off, count faults and patches per frame, and confirm convergence; record the result and the rollback
- [x] 5.5 Update platform attribution if new platform code is adapted, the CLI help, and the design's measurement section; verify the documented commands run as written (no new adapted platform code; the window uses documented OS APIs)

## Workflow follow-up

- Archive `add-fastmem-window` after `add-r3000-jit` is archived and all suites pass.
- Verify the archived `platform/guest-window` and `emulator/block-execution` specs reflect the implemented behavior.
