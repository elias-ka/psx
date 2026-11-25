# Tasks

## 1. Share the region type

- [x] 1.1 Move the three-value enum from `src/v2/disc.h` to a new `src/v2/region.h`
      as `ConsoleRegion` (the `Region` name is the bus I/O map entry), keep
      `using DiscRegion = ConsoleRegion;` in `disc.h`, and add the
      header to CMake if needed; verify `cmake --build --preset x64-windows-rel
      --target psx2 psx2_test` succeeds with no call-site changes
- [x] 1.2 Add `MachineConfig.region` and `Machine.region` (default America) and a
      `Cdrom.region` copied at `cdrom_init`, preserved by `cdrom_reset` and
      `machine_reset`; verify `ctest --test-dir out/build/x64-windows -R psx2
      --output-on-failure` still passes unchanged

## 2. Console region resolution

- [x] 2.1 Add `region_from_exe(Str exe_data, ConsoleRegion fallback)` in
      `src/v2/region.cpp` scanning the marker at `0x4C` for `for Europe area`,
      `for Japan area`, and `for North America area`, case-insensitively
      (`ps1_docs/cdr/cdromfileformats/executables.md`); verify with new
      `psx2_test` checks in `src/v2/test_base.cpp` for a Europe header, a Japan
      header, an America header, and a zero-filled header, then run
      `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`
- [x] 2.2 Add `--region auto|america|europe|japan` to `parse_args`, the usage
      text, and startup resolution: explicit selection, then the EXE header,
      then the disc license (passing the resolved-or-America value to
      `disc_load`), then America; print the resolved region next to the disc
      mount line; verify `psx2 roms/SCPH1001.BIN --region japan` prints Japan,
      `--region europe` with the Ridge Racer (Europe) cue prints Europe, an
      unknown value exits with an error, and `auto` with the cue still prints
      Europe
- [x] 2.3 Add `region_from_bios(Str bios_data, ConsoleRegion fallback)` in
      `src/v2/region.cpp` reading the version string at `0x7FF32`, requiring
      the `System ROM Version ` prefix and mapping the last letter (`A`, `E`,
      `J`) (`ps1_docs/kernelbios/versions.md`); use it as the disc default and
      the lowest-priority source; verify with `psx2_test` checks for Europe,
      America, Japan, a letter-less string, and a short buffer, and with
      `psx2 roms/SCPH5502.BIN` and `psx2 roms/SCPH-102B.BIN` printing Europe
      and `psx2 roms/SCPH1001.BIN` printing America

## 3. CD-ROM region reporting

- [x] 3.1 Switch `GetID` and `Test 22h` in `src/v2/cdrom.cpp` to `cdrom->region`
      (`ps1_docs/cdr/cdromdrive.md`) and update the existing region checks in
      `src/v2/test_base.cpp` to configure the machine region instead of setting
      `disc.region`; verify `ctest --test-dir out/build/x64-windows -R psx2
      --output-on-failure` passes and a manual `--trace-cd` run shows `SCEE` and
      `for Europe` for the European cue

## 4. Video standard at game start

- [x] 4.1 Add a GPU helper that sets or clears `GP1(08)` bit 3 and the matching
      GPUSTAT mode bits, make the `GP1(08)` handler use it, and call it from
      `psx_exe_load` with `machine->region` so Europe starts PAL; verify with the
      Ridge Racer (Europe) cue that GPUSTAT bit 20 reads set and the presented
      fields are paced at ~50 Hz rather than ~60 Hz, and with an American title
      that bit 20 is clear and fields stay at ~60 Hz

## 5. Integration validation

- [x] 5.1 Build `psx2 psx2_test psx2_test_cpu psx2_test_peterlemon` and run
      `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`
- [x] 5.2 Run `./out/build/x64-windows/src/v2/psx2_test_peterlemon --manifest
      roms/tests/peterlemon_cpu_tests.txt` and confirm no CPU regression
- [x] 5.3 Run the European cue with `--trace-cd` and record the reported region,
      the `GetID`/`Test 22h` responses, and the PAL pacing; note whether the
      CD-init stall from `investigate-cd-init-completion` still limits the run
- [x] 5.4 Run an American disc and confirm it still resolves to America, reports
      `SCEA`/`for U/C`, and keeps NTSC pacing

## Workflow follow-up

- Commit the enum move, the resolution work, the CD reporting switch, and the
  PAL startup separately once each builds and the relevant checks pass.
- Archive the change after a PAL title and an American title are both validated.

## Validation notes

- 2026-11-25: `psx2`, `psx2_test`, `psx2_test_cpu`, and `psx2_test_peterlemon`
  build; `ctest --test-dir out/build/x64-windows -R psx2` passes 16/16 and the
  PeterLemon suite passes 29/29.
- `--region japan` prints `console region: Japan`; an unknown value exits with
  the mode error; `auto` reads a Europe-patched test EXE header as Europe and
  the Amidog test EXEs' North America marker as America.
- BIOS detection: `roms/SCPH5502.BIN` and `roms/SCPH-102B.BIN` print
  `console region: Europe`, and `roms/SCPH1001.BIN` prints America;
  `psx2_test` covers the Europe/America/Japan letters, a letter-less string,
  and a short buffer.
- `psx2_test` covers `GetID` (`SCEA`/`SCEE`/`SCEI`) and `Test 22h`
  (`for U/C`/`for Europe`/`for Japan`) through the console region.
- Pending: none. The game runs below cover the PAL and American paths.
- Game runs (2026-11-25):
  - Castlevania: Symphony of the Night (USA) with `SCPH1001`: region America,
    `video=NTSC`, `field_ms=16.71`, 59.8 fps over 11.9 s.
  - Rayman (Europe) and Ridge Racer (Europe) with `SCPH5502`: region Europe,
    `video=PAL`, `field_ms=20.10`, 51.8 fps over 11.9 s including the BIOS's
    NTSC phase; the steady-state PAL field is 20.1 ms (49.8 Hz).
  - `gpu_apply_region` at game start: a Europe-header test EXE on the American
    BIOS prints `(video PAL)`, the American test EXE prints `(video NTSC)`, and
    a zero-header test EXE on `SCPH5502` resolves Europe and prints PAL.
- `--trace-cd` on the European cues shows the boot `Init`; neither European
  title issues `GetID` or `Test 22h` during the captured runs, so those
  responses are covered by `psx2_test`. The CD-init stall still limits Rayman
  and Ridge Racer: no CD command follows `Init` in the captured window.
- `--audio-stats` now also reports the video standard, field duration, frame
  count, and fps; it made the PAL pacing check measurable.
