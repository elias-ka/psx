# Implementation Notes

## Window title

Observed on a windowed smoke run:

```text
psx2 roms/SCPH1001.BIN --exe .../CPUTest/CPU/ADDU/CPUADDU.exe --no-audio
MainWindowTitle = "psx2 | CPUADDU"
```

The disc path is covered by the foundation tests:

- a CUE with `TITLE "Test Disc"` reports `disc_title() == "Test Disc"`;
- the test ISO image carries `PSX2 TEST DISC` in the primary-volume identifier
  and reports the same through `disc_title()`.

## Verification

- `psx2_test` passes, including the new `path_stem` cases and the CUE/ISO
  title checks.
- Windows Release `ctest -R psx2`: 16/16 passed (108.45 s).
- `openspec validate add-window-title --strict` passes.
