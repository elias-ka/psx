# Design

## Context

The GTE is part of the PS1 CPU chip and is reached only through COP2. The
authoritative behavior is `ps1_docs/cpu/gte/geometrytransformationenginegte.md`:
the data registers (cop2r0-31), control registers (cop2r32-63), the 44-bit MAC
limits, the saturation flags in FLAG, and the UNR reciprocal division used by
RTPS/RTPT. `ps1_docs/cpu/cpuspecifications.md` covers COP2 moves, the
one-instruction coprocessor load delay, LWC2/SWC2, and the always-false
coprocessor condition used by BC2F/BC2T.

The current CPU stores COP2 in a plain `u32 cop2[32]` array. That is enough for
software that only round-trips data registers, but it cannot produce geometry,
and the control half, loads/stores, and commands are absent.

## Goals / Non-Goals

**Goals:**

- Run the complete valid GTE command set with the documented register results.
- Report the documented saturation and overflow flags.
- Match the real register packing, sign extension, FIFO movement, and reset.
- Keep COP2 access correct from the CPU: moves, loads/stores, commands, branches.
- Validate against the JaCzekanski GTE register and command suite.

**Non-Goals:**

- Per-command cycle counts, GTE pipeline stalls, and COP2 store-delay modeling.
- Undocumented command encodings or the reserved/MVMVA-garbage behavior beyond
  what the documented command set requires.
- Any BIOS/game-specific shortcut, display composition, or asset recognition.
- Changing the CPU/GPU ratio or the existing bus/GPU behavior.

## Decisions

### Store the GTE inline in `Cpu`

`Cpu` owns a `Gte` struct with the data and control register files plus the
latched command fields. `cpu_reset` zeroes it through the GTE reset entry point.
The struct is plain data, arena-backed through the existing machine allocation,
and has no pointers or allocations.

Alternative considered: keep the `u32 cop2[32]` array and add side tables.
Rejected because the engine needs typed 16-bit/32-bit fields and FIFO indices,
and a second source of truth would drift.

### Follow the documented packed register layout

Vectors are `s16` triplets, SXY/SZ/RGB are FIFO arrays, and the three 3x3
matrices use the documented 32-bit packing
(`RT11RT12`, `RT13RT21`, `RT22RT23`, `RT31RT32`, `RT33`). The engine reads and
writes individual elements through a matrix helper; the CPU-visible words are
assembled explicitly so the implementation does not depend on struct padding or
host endianness.

The control half stores 16-bit registers as `s16`/`u16` and 32-bit registers as
`s32`/`u32`. `CFC2` sign-extends the 16-bit registers, and H keeps the documented
sign-extension bug. FLAG masks writes to `0x7FFFF000` and recomputes bit 31 from
the error bits on read.

### Use 64-bit intermediates and saturate explicitly

Every multiplication/addition uses `s64`, then passes through the MAC range check
before the `sf` shift. The MAC registers store the shifted 32-bit result; IR0,
IR1-3, SXY, SZ, RGB, and OTZ clamp to their documented ranges and set the matching
FLAG bits. IR3 uses the documented special case: the saturation test is performed
on `MAC3 SAR 12` regardless of `sf`, while the stored value follows `sf` and `lm`.

Alternative considered: 32-bit intermediates. Rejected because the documented
products and the RTPS accumulation exceed 32 bits before saturation.

### Use the UNR table for RTPS/RTPT division

`H / SZ3` is implemented with the documented leading-zero normalization and
257-entry UNR reciprocal table, including the `1FFFFh` saturation and the
overflow-flag bits. This matters because the fast division is observably
different from exact division near the edges.

The depth-cue result, SX2/SY2, and SZ3 are computed in the documented order:
transform, IR3/SZ3, division, screen X/Y, then IR0/MAC0.

### Keep the CPU wiring explicit

- MFC2/CFC2 queue the result through the existing load-delay path.
- MTC2/CTC2 write the engine immediately.
- LWC2/SWC2 use the normal aligned word load/store path with COP2 enable checks.
- COP2 commands latch `sf`, `lm`, `mx`, `v`, and `cv` from the low 25 bits of
  the instruction and dispatch on the real opcode bits.
- BC2F always branches and BC2T never does; the delay slot executes either way.
- The existing CU2 check still raises a coprocessor-unusable exception first.

Alternative considered: move GTE command execution into a CPU opcode table
entry. Rejected because the command field lives in the COP2 instruction word and
the existing `op_cop2` handler is the natural place to distinguish moves,
branches, and commands.

## Risks / Trade-offs

- **Register packing bugs** -> the full register test suite covers every data
  and control register, including sign extension and FIFO mirrors.
- **Flag edge cases** -> the command suite compares all 64 registers after each
  command; the `sf`, `lm`, `mx`, `v`, and `cv` variants are included.
- **No timing modeling** -> programs that depend on GTE stalls will run faster
  than hardware. The emulator's high-level CPU stepping already does not model
  per-instruction timing, so this is consistent with the current scope.
- **Test depends on the BIOS** -> the CTest entry is gated on
  `roms/SCPH1001.BIN`; the manifest entry remains available for manual runs.
- **Future 2 MB VRAM / command variants** -> the GTE does not depend on VRAM, so
  those changes are independent.

## Migration Plan

No data migration. Rollback is a revert of `gte.*`, the CPU COP2 wiring, the
CMake source list, and the manifest/CTest entry. The existing PeterLemon and GPU
manifests gate the CPU/GPU side.

## Verification

- `psx2_test_cpu --bios roms/SCPH1001.BIN --manifest roms/tests/cpu_tests.txt`
  passes `cop`, `code-in-io`, and `gte-test-all`; the GTE suite reports 1150
  passed and 0 failed.
- `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` passes all
  registered tests, including the GTE suite when the BIOS is present.
- The PS-EXE and GPU manifests are unchanged and remain green.

## Open Questions

- The COP2 store delay and per-command stall cycles can be added when a title
  needs them; the GTE results themselves do not depend on them.
- The reserved command numbers and the MVMVA reserved-matrix quirk are
  implemented as documented; any further hardware quirks would need measured
  evidence rather than guesses.
