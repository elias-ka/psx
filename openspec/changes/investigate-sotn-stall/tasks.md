# Tasks

## 1. Trace state and window

- [x] 1.1 Add `TraceDev` (file, field, counters, PC table, last-PC ring) and a
      `Machine::trace_dev` pointer that is null in normal runs. Add
      `--trace-dev PATH`, open the file in `run`, and fail loudly if it cannot
      be opened. Verify a run with the flag creates a file and a run without it
      is unchanged.
- [x] 1.2 Scope the trace to the `--trace-field` field, dump the field-end
      section when the field advances, and close the file after the worker
      joins. Verify the file contains exactly one field's section.

## 2. Device access log

- [x] 2.1 Hook the `machine_io_read/write`, SPU, MDEC, and DMA callbacks with
      the field, cycle, PC, direction, region, offset, and value. Verify a
      known access from the boot (for example the CD `Init` command or a CD
      register read) appears with the expected PC and offset.
- [x] 2.2 Cap the access lines and record whether the cap was hit. Verify a
      busy field stops at the cap instead of growing without bound.

## 3. PC histogram

- [x] 3.1 Record block-entry PCs in `machine_run` while the trace field is
      active, into the fixed open-addressed table and the last-PC ring. Verify
      a known polling loop appears as a repeated PC.
- [x] 3.2 Dump the top 16 PCs and the last 64 PCs at the field boundary.
      Verify the counts and order against the known loop.

## 4. Investigate SotN

- [x] 4.1 Run SotN from the cue with `--trace-dev` at the field after
      `DRA.BIN`/`F_MAP.BIN` are loaded (start with the field where the GPU
      trace was empty). Record the hot PC, the register it polls, and the
      device it belongs to in `design.md`.
- [x] 4.2 If the first field is inconclusive, repeat at an earlier field and
      record the narrowing. If a device category is missing, add it before the
      next run.
- [x] 4.3 Use the finding to name the follow-up: CD-ROM sound-map XA, SPU,
      memory card, timer, or a CPU/game-code issue. Do not fix it in this
      change; capture it as a separate change.

## 5. Verification

- [x] 5.1 Build all targets and run
      `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`.
- [x] 5.2 Run the emulator without `--trace-dev` and confirm the trace pointer
      is null and startup output is unchanged.
- [x] 5.3 Record the trace command and the finding in this change so the next
      session can reproduce it.

## Workflow follow-up

- Archive the change after the investigation result is recorded and the
  follow-up is captured.
