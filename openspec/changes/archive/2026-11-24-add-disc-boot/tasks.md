# Tasks

## 1. Volume reader

- [x] 1.1 Add `disc_boot_exe` to `src/v2/disc.{h,cpp}`: read the primary volume
      descriptor, walk the root directory, parse `SYSTEM.CNF`, normalize the
      `BOOT` path, and copy the executable into the arena. Verify with a
      synthetic ISO9660 image containing `SYSTEM.CNF` and a small PS-X EXE.
- [x] 1.2 Add `test_disc_boot_exe` to `src/v2/test_base.cpp` covering the
      standard path, lowercase/forward-slash normalization, and the missing
      `SYSTEM.CNF` and missing-file diagnostics. Verify `psx2_test` passes.

## 2. Host wiring

- [x] 2.1 In `src/v2/main.cpp`, when a disc is mounted and no host `--exe` is
      given, resolve the disc boot executable and use it as the sideload
      payload; keep a host `--exe` as the override and report a resolution
      failure instead of running the shell. Verify the existing `--exe` paths
      are unchanged.
- [x] 2.2 With no BIOS, load the disc executable directly and keep the existing
      no-BIOS behavior for host PS-EXEs. Verify a self-contained case is
      unchanged.

## 3. Verification

- [x] 3.1 Build `psx2`, `psx2_test`, `psx2_test_cpu`, `psx2_test_peterlemon`,
      and `psx2_test_spu` with the `x64-windows-rel` preset and run
      `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`.
- [x] 3.2 Boot the SotN cue with the BIOS and no `--exe`: confirm the SCE logo
      frames, the disc executable's entry point, and CD reads after the
      sideload (`--trace-cd`). Record the result.
- [x] 3.3 Boot the same cue with a host `--exe` and confirm the host file still
      wins.
- [x] 3.4 Re-capture the cycle-mode SPU WAVs and compare SHA-256 with the
      previous baseline; the disc change must not alter headless audio.

## Workflow follow-up

- Archive the change after the review requirements are satisfied.
