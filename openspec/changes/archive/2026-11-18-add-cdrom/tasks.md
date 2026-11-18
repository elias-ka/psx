# Tasks

## 1. Platform file mapping and disc model

- [x] 1.1 Add `FileMap` plus `file_map`/`file_unmap` to `src/v2/base.h` and implement them in `win32_base.cpp` and `posix_base.cpp`; keep OS headers out of `base.h`. Verify with a `psx2_test` check that maps a generated temporary file, reads its bytes, and unmaps it, then run `ctest --test-dir out/build/x64-windows -R psx2_base --output-on-failure`.
- [x] 1.2 Add `src/v2/disc.h` with `DiscFile`, `DiscTrack`, `Disc`, `DiscRegion`, and MSF/BCD helpers. Cite `ps1_docs/cdr/cdromformat.md` for the 150-sector offset. Verify with `psx2_test` checks that LBA 0 maps to `00:02:00`, LBA 150 maps to `00:04:00`, the inverse conversion holds, and a non-BCD byte is rejected.
- [x] 1.3 Implement cue parsing from text (`disc_parse_cue`) and the single-track ISO path, resolving `FILE` entries relative to the cue, rejecting unsupported track modes, and building the track table and lead-out. Verify with `psx2_test` checks over synthetic cue text: a fourteen-track mixed-mode disc, a two-file cue, and the lead-out at the last track's end.
- [x] 1.4 Implement sector extraction: raw Mode 2 Form 1 user data at offset 24, Mode 1 at offset 16, whole-sector-minus-sync at 2340 bytes, and synthesized headers for 2048-byte ISOs. Verify with `psx2_test` checks over a synthetic 2352-byte sector buffer and a 2048-byte ISO sector.
- [x] 1.5 Implement position lookup (track, index, relative and absolute BCD MSF) and the license-area region detection from sector 4. Verify with `psx2_test` checks for a data position, an audio position, a position past the lead-out, the three region strings, and the ISO default; run `ctest -R psx2_base`.

## 2. CD-ROM host interface and interrupt causes

- [x] 2.1 Add `src/v2/cdrom.h` and `src/v2/cdrom.cpp` with the `Cdrom` struct, `INTERRUPTS_IRQ_CDROM = 2`, and interception of `0x1F801800..0x1F801803` inside `machine_io_read/write` with lane-recovered writes. Add the optional `Disc` to `MachineConfig` and embed `Cdrom` in `Machine`. With no image, the range reads zero and writes are ignored. Verify the build succeeds and `psx2_test_cpu --bios roms/SCPH1001.BIN --manifest roms/tests/cpu_tests.txt` still passes.
- [x] 2.2 Implement the register file: bank selection and readback, `HSTS` replication on a 32-bit read of `0x1F801800`, parameter and result FIFO flags and padding, `HINTSTS`/`HINTMSK` reserved bits reading one, and the `HCLRCTL` parameter-clear and decoder-reset bits. Verify with `psx2_test` register checks and run `ctest -R psx2_base`.
- [x] 2.3 Add the cause queue (one visible cause plus a small FIFO) and the `cdrom_step` command pickup. Assert interrupt source 2 from `(HINTSTS & HINTMSK) != 0` in `machine_step`, next to `sync_gpu_irq`. Verify with a `psx2_test` check that an acknowledge followed by a completion delivers in order, that `HCLRCTL` promotes the queued cause, and that a masked cause leaves source 2 clear.
- [x] 2.4 Implement the command dispatch skeleton, the parameter FIFO pickup, and the error path (`11h`, `40h`) plus `Nop`, `Getparam`, `Test 20h/21h/22h`. Use `95h 07h 24h C1h` for the version. Verify with `psx2_test` checks for the Nop status, the `Getparam` response, the Test responses, and an unsupported command.

## 3. Drive state, TOC, location, and identification

- [x] 3.1 Implement `Setloc`, `SeekL`, `SeekP`, and `GetlocL`/`GetlocP`, including the seeking status bit, the fixed 30000-cycle seek delay, the seek-past-lead-out error, and the no-data error for `GetlocL`. Verify with `psx2_test` checks on a synthetic disc for the seek status transition and both location responses.
- [x] 3.2 Implement `GetTN` and `GetTD` from the track table with BCD output, lead-out for parameter `00h`, and the invalid-parameter error for a missing track. Verify with `psx2_test` checks on the fourteen-track synthetic disc.
- [x] 3.3 Implement `Init`, `Standby`, `Pause`, `Stop`, `Mute`, `Demute`, `Setmode`, and `Setfilter`, including `Init` setting mode `20h`, `Stop` clearing the motor and reading bits, and reset returning to bank 0 with empty FIFOs and a cleared `HINTMSK` while keeping the disc mounted. Verify with `psx2_test` status checks and a `Getparam` check after `Init`.
- [x] 3.4 Implement `GetID` with the acknowledged status, `02h` completion status, flags, type `20h`, ATIP `00h`, and the region's SCEx string, plus the no-disc error when no image is attached. Verify with a `psx2_test` check that an American image ends the response with `53h 43h 45h 41h`, and run `ctest -R psx2_base`.

## 4. Read engine, data port, and DMA channel 3

- [x] 4.1 Implement `ReadN`/`ReadS`: the acknowledge, the 451584-cycle single-speed and 225792-cycle double-speed sector clock, position advance, data-ready posting with newest-sector skipping, the reading status bit, and the end cause at the lead-out. Verify with a `psx2_test` check that advances the controller clock and observes the documented cause spacing and status.
- [x] 4.2 Implement the data window: `HCHPCTL.BFRD`, `DRQSTS`, `RDDATA` in 2048- and 2340-byte forms, 32-bit reads returning four successive bytes, end padding, and clearing the request flag at the end. Verify with a `psx2_test` check for both window sizes and the word read.
- [x] 4.3 Implement the documented XA filtering: consume Mode 2 real-time audio sectors when `Setmode` bit 6 is set, drop filter mismatches when bit 3 is set, and deliver all other sectors. Verify with `psx2_test` checks over synthetic Mode 2 sectors with and without the real-time submode bits.
- [x] 4.4 Add `DMA_CHANNEL_CDROM = 3` and `dma_run_cdrom`: manual-sync word count from `BCR` low 16, request-mode block size times count, RAM writes in ascending order, and completion through `dma_finish_channel`. Verify with a `psx2_test` check that 2048 prepared bytes land at `MADR`, `D3_CHCR` clears its start bit, and the `DICR` rules apply.
- [x] 4.5 Handle a channel 3 start with an empty data window by completing and releasing the channel, recording a diagnostic. Verify with a `psx2_test` check that the channel does not remain busy, then run `ctest -R psx2_base`.

## 5. Frontend, command line, and tracing

- [x] 5.1 Add `--cd PATH` to `src/v2/main.cpp`: load a `.cue`, `.bin`, or `.iso` through the disc layer, copy the `Disc` into `MachineConfig`, and unmap the files after the run. Update `--help`. Verify the build succeeds and `--help` lists the option.
- [x] 5.2 Add `--trace-cd`, printing command bytes, parameters, response bytes, sector LBAs, and DMA word counts. Verify that a boot with an image prints a trace containing `Test 20h`, `GetID`, `GetTN`, and at least one `Setloc`/`ReadN` pair; cite `ps1_docs/cdr/cdromdrive.md` for the command meanings.
- [ ] 5.3 Verify the retail milestone with a user-supplied image: `psx2 roms/SCPH1001.BIN --cd <retail>.cue --trace-cd` reaches the game's own executable through the BIOS loader. Recommended first target: Crash Bandicoot (USA, SCUS-94900), a single Mode 2 data track that isolates the data path; use Ridge Racer (USA, SLUS-00540) afterwards to exercise a fourteen-track mixed-mode TOC. Record the first observable screen and the first missing subsystem (expected: minimal SPU) in the change notes. The image is not vendored.
- [x] 5.4 Verify the sideload path still works with a disc mounted: `psx2 roms/SCPH1001.BIN --exe roms/tests/bin/cpu/cop.exe --cd <image>` reaches the sideload hook and the expected TTY output. If a mounted disc changes the BIOS boot path, record the finding and fall back to documenting disc-boot-only runs.

## 6. Integration verification

- [x] 6.1 Build every target (`psx2`, `psx2_test`, `psx2_test_cpu`, `psx2_test_peterlemon`, `psx2_test_gpu`) and confirm zero warnings-as-errors regressions.
- [x] 6.2 Run the full suite: `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`, `./out/build/x64-windows/src/v2/psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`, and `psx2_test_cpu --bios roms/SCPH1001.BIN --manifest roms/tests/cpu_tests.txt`; all pass.
- [x] 6.3 Compare implemented behavior with the delta specs in `specs/emulator/cdrom`, `specs/emulator/disc`, and `specs/emulator/dma`, and record deliberate deviations (command pickup timing, seek model, synthesized SCEx, skipped spin-up) in `design.md`.
- [x] 6.4 Confirm the inert default: boot the BIOS with no `--cd` and verify the windowed and headless runs behave as before the change, then run `ctest -R psx2_base`.

## Verification notes

- A retail disc image and the BIOS are user-supplied and not vendored. The
  runtime milestone is the BIOS loading the game's own executable from the
  disc; game-specific failures after that are follow-up changes.
- Task 5.3 remains open because no retail image is available in this workspace.
  With a blank ISO the BIOS reaches CD init (`Test 20h`), and the sideloaded
  JaCzekanski `getloc` ROM exercises `Setloc`, `SeekL`, `GetlocL`, `GetlocP`,
  `Setmode`, `ReadN`, and `Pause` with correct responses and sector pacing.
- The `--trace-cd` run showed `Test 20h`, `Nop`, `Setloc`, `ReadN`, `Getloc`,
  response bytes, and sector LBAs. `GetID` and `GetTN` are covered by
  `psx2_test`; no available prebuilt client sends them during a trace run.
- The first expected follow-up is a minimal SPU stub (registers, SPU RAM,
  DMA channel 4, IRQ9, `SPUSTAT` transfer-busy) to satisfy a game's sound
  initialization. Audio synthesis and MDEC are separate later changes.

## Workflow follow-up

- Review the completed work, then archive the change with `/opsx-archive`.
- After archiving, confirm `openspec/specs/emulator/cdrom/spec.md` and
  `openspec/specs/emulator/disc/spec.md` contain the implemented requirements
  and that `openspec/specs/emulator/dma/spec.md` includes the CD-ROM transfer
  requirement.
