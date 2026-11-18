# Tasks

## 1. Access costs and CPU cycle reporting

- [ ] 1.1 Add a 64 KiB page-cost table to `Bus` (`page_cycles`, filled when regions register) and `bus_data_cycles(bus, addr)` plus a cached-fetch predicate. Use 1 for scratchpad, 5 for on-die I/O, 7 for main RAM, and 27 for BIOS ROM; let `machine_io_write` update the BIOS cost to 33 when the CD-ROM `COM_DELAY` configuration is programmed. Cite `ps1_docs/cpu/cpuspecifications.md` and `ps1_docs/system/memorymap.md`. Verify with `psx2_test` checks for each region and run `ctest -R psx2_base`.
- [ ] 1.2 Change `cpu_step` to return the instruction's cycle count: one for ALU/branch/jump/coprocessor moves, the region cost for loads, one for stores, one for a cached instruction fetch, and the region cost for a KSEG1 fetch. Keep the existing return value unused by callers. Verify with `psx2_test` running crafted instructions at known addresses: NOP in cached RAM 1, RAM load 7, scratchpad load 1, on-die load 5, BIOS fetch 27, store 1.
- [ ] 1.3 Remove `MACHINE_CPU_CYCLES_PER_STEP` and pass the CPU step's cycles to `gpu_step`, `timers_step`, `sio0_step`, and `cdrom_step`; return the same count from `machine_step`. Verify the build and a `psx2_test` field check: NOPs until one NTSC field completes advance exactly 564480 cycles.

## 2. Multiply/divide, GTE, and DMA time

- [ ] 2.1 Add an absolute CPU `cycles` counter and `muldiv_ready` time. `mult`/`multu` complete in 6, 9, or 13 cycles from the magnitude of `rs`; `div`/`divu` in 36; `mflo`/`mfhi` add the remaining stall; a new operation replaces the pending one and `mthi`/`mtlo` abort it. Verify with `psx2_test` checks for each band, the divide, the stalled read, and replacement.
- [ ] 2.2 Add GTE command latencies to the COP2 step (`RTPS` 15, `NCLIP` 8, `NCDT` 44, and the rest from `ps1_docs/cpu/`), leaving the GTE arithmetic synchronous. Verify with `psx2_test` checks for the three named commands and run `ctest -R psx2_base`.
- [ ] 2.3 Change `dma_tick` to take the instruction's cycles and keep the deferred-interrupt rule, including the handler-return requirement. Verify the existing DMA channel-flag and handler tests plus `psx2_test`; if the larger instruction costs expire the deferral inside a handler, raise the minimum deferral and record the change in `design.md`.

## 3. Boot path

- [ ] 3.1 Confirm the sideload path is unaffected: `psx2 roms/SCPH1001.BIN --exe roms/tests/bin/cpu/cop.exe --headless` reaches the hook and prints its full TTY log, and `psx2_test_cpu --bios roms/SCPH1001.BIN --manifest roms/tests/cpu_tests.txt` passes. Do not add an emulator-side `_96_init` call or any other boot hook.
- [ ] 3.2 Run the boot spike with the real BIOS and a mounted disc: `psx2 roms/SCPH1001.BIN --cd <image>.cue --headless --trace-cd`. The trace must progress past `Test 20h`/`Nop` to the disc loader (`GetID`, `GetTN`, `Setloc`, `ReadN`). Record the field/VSync state and the first command after the pad driver. If it still stops at the SCE logo, record the remaining blocker and pause before adding a presentation fix.
- [ ] 3.3 Verify the retail milestone with a user-supplied image: `psx2 roms/SCPH1001.BIN --cd "Crash Bandicoot (USA).cue" --trace-cd` reaches the game's own boot executable and the first observable screen. The image is not vendored; leave this task open until it is available.
- [ ] 3.4 Confirm no boot workaround was added: `--exe` remains a test shortcut, `--cd` alone is the retail path, and the BIOS loader and `_96_init` run unchanged. Verify by diff review and by repeating the `--cd` trace.

## 4. Integration

- [ ] 4.1 Build every target (`psx2`, `psx2_test`, `psx2_test_cpu`, `psx2_test_peterlemon`, `psx2_test_gpu`) and confirm zero warnings-as-errors regressions.
- [ ] 4.2 Run the full suite: `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`, `psx2_test_cpu --bios roms/SCPH1001.BIN --manifest roms/tests/cpu_tests.txt`, `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`, and `psx2_test_gpu --manifest roms/tests/gpu_tests.txt`. Fix timing-sensitive failures rather than changing budgets silently.
- [ ] 4.3 Compare implemented behavior with `specs/emulator/cpu` and `specs/emulator/machine` and record deliberate simplifications (load shadow, i-cache refill, BIOS 27/33, COP0/COP2 delays) in `design.md`.
- [ ] 4.4 Measure one manifest's runtime before and after the change and record the performance delta in the change notes; no fixed budget is required.

## Verification notes

- The retail image is user-supplied. `--cd` alone is the milestone; `--exe` is not.
- The per-instruction model is necessary for the boot path but may not be sufficient. If the shell still stalls, the remaining cause is recorded before the SCE-logo presentation change is proposed.

## Workflow follow-up

- Review the completed work, then archive the change with `/opsx-archive`.
- After archiving, confirm `openspec/specs/emulator/cpu/spec.md` and
  `openspec/specs/emulator/machine/spec.md` contain the implemented timing
  requirements.
