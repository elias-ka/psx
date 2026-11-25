# Tasks

## 1. Spike the full BIOS disc boot

- [x] 1.1 Add a temporary diagnostic switch (or a local-only patch) that keeps
  the disc mounted but skips `disc_boot_exe` and the disc sideload, then run
  Rayman headless with `--trace-cd` and `--trace-dev` and record the first PC,
  register, or CD event where the BIOS shell stops.
  Verify: the trace files and the recorded stall point are in the change notes.
- [x] 1.2 Compare the stall with `ps1_docs/kernelbios/cdrom-functions.md`,
  `ps1_docs/kernelbios/file-functions.md`, and `ps1_docs/cdr/cdromdrive.md`,
  then record whether it is a CD device gap or a kernel/shell behavior that is
  out of scope. Verify: the finding is written in `design.md` with a named
  missing event or a stop-and-reassess decision.

## 2. Switch disc boot to the BIOS shell

- [x] 2.1 In `src/v2/main.cpp`, when a disc is mounted, a BIOS is supplied, and
  no `--exe` is given, do not call `disc_boot_exe` and leave
  `Sideload::pending` false so the BIOS runs through the shell. Verify: the
  run no longer prints `sideloaded EXE` and the BIOS continues past
  `80030000h`.
- [x] 2.2 In `src/v2/main.cpp`, report a clear diagnostic and exit when a disc
  is mounted without a BIOS and no host `--exe` is given. Verify: the command
  prints the diagnostic and does not attempt a host disc executable load.
- [x] 2.3 Keep the host `--exe` path: with a BIOS it still sideloads at the
  hook; without a BIOS it still loads directly. Verify: both runs print the
  expected `sideloaded EXE` or direct-load message.
- [x] 2.4 Update the boot wording in `AGENTS.md` so disc games boot through the
  BIOS shell and only host `--exe`/tests use the sideload hook. Verify: the
  document matches the implemented behavior.

## 3. Remove the host ISO9660 boot reader

- [x] 3.1 Remove `disc_boot_exe` from `src/v2/disc.h`, delete
  `src/v2/disc_iso.cpp`, and remove it from `src/v2/CMakeLists.txt`; keep the
  image, track, sector, MSF, and region services. Verify: the `psx2` target
  builds without the removed source.
- [x] 3.2 Remove or rewrite the `write_disc_boot_image` and `disc_boot_exe`
  tests in `src/v2/test_base.cpp`; keep the cue, ISO, track, and region tests.
  Verify: `cmake --build --preset x64-windows-rel --target psx2_test` and
  `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` pass.
- [x] 3.3 Confirm region selection without the EXE header: Rayman still reports
  `console region: Europe` from the disc license or the BIOS. Verify: the
  headless run prints the expected region.

## 4. Fix the CD behavior exposed by the shell boot

- [x] 4.1 Implement `ReadTOC` (`1Eh`) so the controller acknowledges and
  completes instead of returning `01 40`, citing
  `ps1_docs/cdr/cdromdrive.md`. Verify: Rayman's trace shows `cmd 1e ReadTOC`
  followed by an acknowledge and completion.
- [x] 4.2 Implement any further CD-ROM command, response, or interrupt fix the
  shell reaches after `ReadTOC`, citing the matching `ps1_docs/` page. Verify:
  the shell reaches the boot executable and the game issues its first CD
  command.
- [x] 4.3 If the fix is a documented fixed behavior that belongs to the disc
  library, add or update the corresponding `test_base.cpp` check; otherwise
  record that the BIOS/disc boot run is the required verification because
  hardware behavior is validated with ROMs. Verify: the chosen verification is
  recorded in the task and the test suite is green.
- [x] 4.4 Run Rayman and SotN from their cues with `--trace-cd`; confirm the
  BIOS boots past the shell, the game starts, and `Setloc`/`ReadN` or `ReadS`
  and sector reads appear without a boot stall. Verify: the trace shows the
  first game CD command and data sectors.

## 5. Integration verification

- [x] 5.1 Build `psx2`, `psx2_test`, `psx2_test_cpu`, and
  `psx2_test_peterlemon` with
  `cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_cpu psx2_test_peterlemon`.
  Verify: the build completes.
- [x] 5.2 Run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`
  and `.\\out\\build\\x64-windows\\src\\v2\\psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`.
  Verify: all tests pass.
- [x] 5.3 Recheck the three boot cases: disc + BIOS, `--exe` + BIOS, and
  `--exe` without BIOS. Verify: the disc boots through the BIOS, the host EXE
  still sideloads, and the direct-load path still works.
- [x] 5.4 Record the Rayman and SotN outcomes and the test commands in
  `tasks.md`. Verify: the change has enough evidence for archive review.

## Verification results

- Rayman (`SCPH-102B.BIN`, PAL cue, headless) reaches the BIOS bootstrap loader,
  prints `EXEC:PC0(801aa610)` and `Execute !`, starts the game, reads
  `Setloc`/`SeekL`/`Setmode`/`ReadN` sectors, and renders the language-selection
  screen (English / Francais / Deutsch) in the field-2001 VRAM dump.
- Disc without a BIOS prints `disc boot requires a BIOS image` and exits 1.
- Host `--exe` with a BIOS prints `sideloaded EXE at entry 80011684 (video PAL)`.
- Host `--exe` without a BIOS prints `sideloaded EXE at entry 80011684 (video NTSC)`.
- `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`: 16/16 passed.
- `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`: 29/29 passed.
- SotN (USA cue, `SCPH1001.BIN`) reaches the bootstrap loader,
  `EXEC:PC0(80010dfc)`, `Execute !`, the `sim:` probe, the pad driver, and
  `Setloc`/`SeekL`/`Setmode`/`ReadN` sector reads; the earlier 16 s shell stall
  is gone.

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived main specs reflect the BIOS disc boot behavior.
