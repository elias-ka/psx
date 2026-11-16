# Proposal

## Why

`psx2` has no GTE (COP2). The CPU currently exposes a 32-word `cop2` array, so
MFC2/MTC2 only round-trip stored words, CFC2/CTC2 are ignored, LWC2/SWC2 are
no-ops, and COP2 commands do nothing. Any software that uses the geometry engine
sees zeroed results, and the SCE splash investigation left the GTE as the last
unimplemented CPU component.

## What Changes

- Add a real Geometry Transformation Engine backed by the COP2 data and control
  register files, with the documented 16-bit/32-bit packing and read-back rules.
- Implement the full valid command set: RTPS, RTPT, NCLIP, AVSZ3, AVSZ4, MVMVA,
  SQR, OP, NCS, NCT, NCCS, NCCT, NCDS, NCDT, CC, CDP, DCPL, DPCS, DPCT, INTPL,
  GPF, GPL.
- Implement the 44-bit MAC limits, IR/IR0/SXY/SZ/RGB saturation, FLAG bits, and
  the UNR reciprocal division used by RTPS/RTPT.
- Wire COP2 into the CPU: MFC2/CFC2 use the one-instruction load delay,
  MTC2/CTC2 write directly, LWC2/SWC2 perform real word transfers, COP2 commands
  dispatch to the GTE, and BC2F/BC2T follow the PS1 rule that the condition is
  always false.
- Add the JaCzekanski `gte/test-all` suite to the CPU test manifest and CTest.
- No BIOS-specific behavior, asset recognition, or display workaround.

## Capabilities

### New Capabilities

- `emulator/gte`: GTE register file, COP2 access, command semantics, saturation
  flags, and UNR perspective division.

### Modified Capabilities

None. The existing `emulator/cpu` requirements still hold; COP2 access is
specified by the new capability.

## Impact

Affected code: `src/v2/gte.h`, `src/v2/gte.cpp`, `src/v2/cpu.h`, `src/v2/cpu.cpp`,
and `src/v2/CMakeLists.txt`. The CPU struct owns the GTE inline, so machine and
snapshot layout changes but no new allocation or lifetime exists.

Test impact: `roms/tests/cpu_tests.txt` gains the `gte-test-all` entry. The test
needs `roms/SCPH1001.BIN` and is registered with CTest only when that file is
present.

Reference material: `ps1_docs/cpu/gte/geometrytransformationenginegte.md` and
`ps1_docs/cpu/cpuspecifications.md`. The command arithmetic was cross-checked
against psxe's GTE implementation.

Out of scope: per-command cycle timing, the COP2 store delay, the GTE pipeline
stalls, and any behavior not exercised by the GTE command set.
