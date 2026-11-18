# Tasks

## 1. Access costs and CPU cycle reporting

- [x] 1.1 Add a 64 KiB page-cost table to `Bus` (`page_cycles`, filled when regions register) and `bus_data_cycles(bus, addr)` plus a cached-fetch predicate. Use 1 for scratchpad, 5 for on-die I/O, 7 for main RAM, and 27 for BIOS ROM; let `machine_io_write` update the BIOS cost to 33 when the CD-ROM `COM_DELAY` configuration is programmed. Cite `ps1_docs/cpu/cpuspecifications.md` and `ps1_docs/system/memorymap.md`. Verify with `psx2_test` checks for each region and run `ctest -R psx2_base`.
      Done: `bus_is_cached`, `bus_data_cycles`, `bus_fetch_cycles`, `bus_set_bios_cycles`; the scratchpad is special-cased because it shares the `1F80h` page with on-die I/O; `test_bus_cycles` covers every region and the 27/33 switch.
- [x] 1.2 Change `cpu_step` to return the instruction's cycle count: one for ALU/branch/jump/coprocessor moves, the region cost for loads, one for stores, one for a cached instruction fetch, and the region cost for a KSEG1 fetch. Keep the existing return value unused by callers. Verify with `psx2_test` running crafted instructions at known addresses: NOP in cached RAM 1, RAM load 7, scratchpad load 1, on-die load 5, BIOS fetch 27, store 1.
      Done: `test_cpu_cycles` checks each case. While verifying the CPU suite, a latent load-delay bug surfaced: an interrupt taken between a load and its delay slot dropped the load. `take_exception` now completes the pending load, matching `ps1_docs/cpu/cpuspecifications.md` ("Caution - Load Delay"), and `test_load_completes_on_interrupt` pins it. See `design.md`.
- [x] 1.3 Remove `MACHINE_CPU_CYCLES_PER_STEP` and pass the CPU step's cycles to `gpu_step`, `timers_step`, `sio0_step`, and `cdrom_step`; return the same count from `machine_step`. Verify the build and a `psx2_test` field check: NOPs until one NTSC field completes advance exactly 564480 cycles.
      Done with one correction: the NTSC field is 566,108 cycles (263 lines of 2152.5), not 564,480, which rounds the line to 2152. `test_machine_cycles` pins 566,108 and the deviation is recorded in `design.md`.

## 2. Multiply/divide, GTE, and DMA time

- [x] 2.1 Add an absolute CPU `cycles` counter and `muldiv_ready` time. `mult`/`multu` complete in 6, 9, or 13 cycles from the magnitude of `rs`; `div`/`divu` in 36; `mflo`/`mfhi` add the remaining stall; a new operation replaces the pending one and `mthi`/`mtlo` abort it. Verify with `psx2_test` checks for each band, the divide, the stalled read, and replacement.
      Done: `test_muldiv_cycles`. `Cpu::cycles_total` is the absolute counter; `design.md` records the exact formulas.
- [x] 2.2 Add GTE command latencies to the COP2 step (`RTPS` 15, `NCLIP` 8, `NCDT` 44, and the rest from `ps1_docs/cpu/`), leaving the GTE arithmetic synchronous. Verify with `psx2_test` checks for the three named commands and run `ctest -R psx2_base`.
      Done: `gte_command_cycles` covers every documented command; `test_gte_cycles` checks RTPS, NCLIP, and NCDT.
- [x] 2.3 Change `dma_tick` to take the instruction's cycles and keep the deferred-interrupt rule, including the handler-return requirement. Verify the existing DMA channel-flag and handler tests plus `psx2_test`; if the larger instruction costs expire the deferral inside a handler, raise the minimum deferral and record the change in `design.md`.
      Done: `dma_tick(Machine*, u32 cycles)` keeps the existing deferral and no change to the minimum was needed; the DMA handler tests and the full suite pass.

## 3. Boot path

- [x] 3.1 Confirm the sideload path is unaffected: `psx2 roms/SCPH1001.BIN --exe roms/tests/bin/cpu/cop.exe --headless` reaches the hook and prints its full TTY log, and `psx2_test_cpu --bios roms/SCPH1001.BIN --manifest roms/tests/cpu_tests.txt` passes. Do not add an emulator-side `_96_init` call or any other boot hook.
      Done: the run prints the kernel banner, `ResetGraph` lines, all 17 `pass - ...` lines, and `Done.`; the manifest reports `3 ran, 3 passed`.
- [x] 3.2 Run the boot spike with the real BIOS and a mounted disc: `psx2 roms/SCPH1001.BIN --cd <image>.cue --headless --trace-cd`. The trace must progress past `Test 20h`/`Nop` to the disc loader (`GetID`, `GetTN`, `Setloc`, `ReadN`). Record the field/VSync state and the first command after the pad driver. If it still stops at the SCE logo, record the remaining blocker and pause before adding a presentation fix.
      Progress and blocker recorded in `design.md`: the pad driver, CD `Test(20h)`, and `Nop` run, the shell draws the SCE logo (verified with a VRAM dump), and it then keeps running its logo frame loop (`0x8003D6FC..0x8003D710`, frame counter at `0x80083C58`, `I_MASK = 0x004D`) without issuing a disc read. No `GetID`/`Setloc`/`ReadN` yet, so the disc loader is still blocked by the shell's logo phase, not by the CD command set.
- [ ] 3.3 Verify the retail milestone with a user-supplied image: `psx2 roms/SCPH1001.BIN --cd "Crash Bandicoot (USA).cue" --trace-cd` reaches the game's own boot executable and the first observable screen. The image is not vendored; leave this task open until it is available.
      Open: the image is available locally, but the shell stops before reading the disc (see 3.2), so the game executable is never loaded.
- [x] 3.4 Confirm no boot workaround was added: `--exe` remains a test shortcut, `--cd` alone is the retail path, and the BIOS loader and `_96_init` run unchanged. Verify by diff review and by repeating the `--cd` trace.
      Done: the diff touches only timing, the bus cost table, and the load-delay rule; no boot hook, no `_96_init`, no presentation change. The `--cd` trace was repeated with the final build.

## 4. Integration

- [x] 4.1 Build every target (`psx2`, `psx2_test`, `psx2_test_cpu`, `psx2_test_peterlemon`, `psx2_test_gpu`) and confirm zero warnings-as-errors regressions.
      Done: all targets link clean with the preset's warnings-as-errors.
- [x] 4.2 Run the full suite: `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`, `psx2_test_cpu --bios roms/SCPH1001.BIN --manifest roms/tests/cpu_tests.txt`, `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`, and `psx2_test_gpu --manifest roms/tests/gpu_tests.txt`. Fix timing-sensitive failures rather than changing budgets silently.
      Done: `ctest` reports 6/6 (psx2_base, cpu help, JaCzekanski, PeterLemon, GPU, amidog) and the manifests report 3/3 CPU, 29/29 PeterLemon, and 19/19 GPU. The JaCzekanski `cop` timeout was a real load-delay bug, fixed rather than budgeted away.
- [x] 4.3 Compare implemented behavior with `specs/emulator/cpu` and `specs/emulator/machine` and record deliberate simplifications (load shadow, i-cache refill, BIOS 27/33, COP0/COP2 delays) in `design.md`.
      Done. The spec deltas now also require a pending load to complete before exception handling.
- [x] 4.4 Measure one manifest's runtime before and after the change and record the performance delta in the change notes; no fixed budget is required.
      Done: CPU manifest 3.35 s -> 7.33 s, PeterLemon manifest 12.32 s -> 11.10 s on this machine; details and per-test numbers are in `design.md`.

## Verification notes

- The retail image is user-supplied. `--cd` alone is the milestone; `--exe` is not.
- The per-instruction model is necessary for the boot path but is not sufficient
  on its own: the shell reaches the SCE logo and waits on a frame counter before
  any disc read. The remaining blocker is recorded in `design.md` before the
  presentation change is proposed.

## Workflow follow-up

- Review the completed work, then archive the change with `/opsx-archive`.
- After archiving, confirm `openspec/specs/emulator/cpu/spec.md` and
  `openspec/specs/emulator/machine/spec.md` contain the implemented timing
  requirements.
