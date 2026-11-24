# Implementation Notes

## Window title

Observed on a windowed smoke run:

```text
psx2 roms/SCPH1001.BIN --exe .../CPUTest/CPU/ADDU/CPUADDU.exe --no-audio
MainWindowTitle = "psx2 | CPUADDU"
```

The user's Crash Bandicoot disc:

```text
psx2 roms/SCPH1001.BIN --cd "C:\Users\Elias\Downloads\Crash Bandicoot (USA)\Crash Bandicoot (USA).cue" --scale 2
MainWindowTitle = "psx2 | Crash Bandicoot (USA)"
```

The CUE has no `TITLE` and the ISO volume identifier is `SCUS-94900`, so the
serial-shaped ID loses to the image file stem. The stem is used verbatim;
`(USA)` is not stripped.

The disc path is covered by the foundation tests:

- a CUE with `TITLE "Test Disc"` reports `disc_title() == "Test Disc"`;
- the test ISO image carries `PSX2 TEST DISC` in the primary-volume identifier
  and reports the same through `disc_title()`.

## Verification

- `psx2_test` passes, including the new `path_stem` cases and the CUE/ISO
  title checks.
- Windows Release `ctest -R psx2`: 16/16 passed (108.45 s).
- `openspec validate add-window-title --strict` passes.
