# Design

## Context

See `proposal.md` — Why. Current state that shapes the approach:

- `main.cpp` reads a PS-EXE and calls `psx_exe_load` before `run()`. It never
  executes BIOS code, even when a BIOS path is supplied.
- `test_harness.cpp` already boots the BIOS until `pc == 0x80030000`
  (`harness_boot_bios`), then calls the same `psx_exe_load`. That is the working
  path this change promotes to the frontend.
- `cpu.cpp` keeps two pending-load slots (`pending_load`, `previous_load`) and
  commits the older one at the end of the next instruction.
- `harness_run_test` calls `tty_contains(tty, "Done.")` after every instruction;
  `str_contains` scans the whole captured buffer, so cost grows with output.
- The amidog log reached 65,536 bytes before the 24M-step budget expired, and
  `Tty` capacity is exactly 64 KiB.

## Goals / Non-Goals

**Goals:**

- Make a BIOS-dependent PS-EXE runnable from `psx2` without changing the
  no-BIOS path used by self-contained ROMs.
- Fix the documented CPU defects the ROM exposes.
- Make harness runs of a large-output ROM fast enough to iterate and to serve as
  a regression test.

**Non-Goals:**

- Automatic BIOS discovery; a BIOS path is still supplied explicitly.
- Emulating kernel, CD-ROM, or memory-card services beyond what a real BIOS
  already provides.
- Changing the GPU: the ROM never reached GPU init in any observed run, so any
  display defect is unproven and out of scope until observed.

## Decisions

### D1 - Boot-then-sideload lives in the run loop, not before it

`main` reads the EXE into the persistent arena but defers loading when a BIOS was
supplied. `run()` receives the PS-EXE bytes plus an "awaiting sideload" flag. In
both loops, after each `machine_step` it checks whether the CPU has reached the
sideload hook; when it has, it calls `psx_exe_load` and clears the flag. The
windowed loop therefore presents boot fields normally, satisfying the
"Windowed sideload presents the boot phase" scenario.

Alternative considered: boot to the hook before creating the window. Simpler,
but the window would be blank for the whole BIOS boot and contradicts the spec.

The flag and the `Str` live on `run()`'s stack; the bytes are already
persistent-arena owned. No new allocation.

The boot budget reuses `HARNESS_DEFAULT_BUDGET` semantics: if the hook is not
reached within the budget, report an error instead of executing the EXE.

### D2 - Reuse the harness helpers rather than duplicate them

`psx_exe_load` and a boot-to-hook helper stay in the harness module and are
called by both the runners and the frontend. The helper needs an optional
per-step callback (or the callers keep their own loops) so the frontend can
present frames and poll the TTY while booting. Chosen: the frontend keeps its
own step loop and only calls the shared `psx_exe_load`; the boot-hook predicate
becomes a small shared helper so the magic address stays in one place.

### D3 - One handler for the whole `opcode 01h` family

Replace the `REGIMM[32]` table with a single `bcondz` handler:

```
bool bgez = (rt & 1) != 0;
u32 rs_value = gpr[rs];                 // read before linking
bool take = ((s32)rs_value < 0) ^ bgez;
if ((rt & 0x1E) == 0x10) gpr[31] = current_pc + 8;
branch_set(target, take);
```

This keeps the documented BLTZ/BGEZ/BLTZAL/BGEZAL behavior, removes the
reserved-instruction exception for undocumented `rt` values, and fixes the
compare-after-link ordering for `rs == 31`.

Alternative considered: keep the table and special-case `rs == 31`. Rejected:
"BRA ADV" covers all 32 encodings, so the table would need 28 more entries with
the same body.

### D4 - Cancel pending load writes with a per-step write mask

Add `u32 written_mask` to `Cpu` (plain field, no allocation). `cpu_step` clears
it before executing, `set_gpr` sets the bit for the register it wrote, and the
end-of-step commit of `previous_load` is skipped when that register's bit is set.
The commit path itself does not set the mask.

`load_merge_base` keeps reading `previous_load`, so LWL/LWR pairs still compose
from the in-flight value; only the writeback is suppressed.

Alternative considered: replace the two-slot model with a DuckStation-style
`load_delay`/`next_load_delay` pair. That would rework every load handler. The
mask expresses the same rule (a later write to the register wins) with ~4 bytes
of state.

### D5 - Exception entry shifts the mode field

Replace `mode = (sr & 0x30) | ((sr & 0x0F) << 2)` with the 6-bit
`mode_bits <<= 2`, i.e. `(sr & ~0x3F) | ((sr & 0x0F) << 2)`. `IEo/KUo` are
shifted out rather than preserved, matching `rfe`'s inverse and
`ps1_docs/cpu/cpuspecifications.md` (SR bit table, "IEc..KUo" note).

### D6 - PRID is a read-only constant

`op_cop0` returns `00000002h` for register 15 reads and ignores writes to it,
instead of relying on `cop0[15]`. The value is documented for the CXD8606CQ core
(`ps1_docs/cpu/cpuspecifications.md`).

### D7 - Incremental completion matching

`TestHarness` gains a scan cursor. Completion testing scans only the new bytes
since the last check, retaining `marker_length - 1` bytes of overlap so a marker
split across two polling boundaries is still found. Cost becomes linear in
output size instead of quadratic.

Alternative considered: test only when a newline arrives. Cheaper still, but it
couples completion detection to line output and would miss markers printed with
`putchar` and no newline.

### D8 - Per-test completion marker in the manifest

Extend the manifest line to `name | exe | log | marker`; a missing fourth field
keeps the current `Done.` marker. `TestEntry` gains a `Str` marker pointing into
the manifest data, which is arena-owned for the runner's lifetime.

### D9 - Forbidden lines in expected logs

An expected-log line starting with `!` is forbidden: the test fails if that text
appears anywhere in the captured output. Everything else keeps the existing
required-substring semantics, and `%` stays the opt-out prefix. This lets the
amidog entry assert "no `error` line" while still requiring `All tests done`.

### D10 - Amidog registration is guarded by file existence

Add `roms/tests/amidog_cpu_tests.txt` with one entry and an expected log. The
CTest registration uses the same `EXISTS` guard as the existing suite because
the ROM binary is a local, untracked download. The expected log requires the
`All tests done` line and forbids ` error ` lines; the buffer must stay under
64 KiB after the CPU fixes, which the overflow flag already reports.

## Risks / Trade-offs

- **Remaining groups may still fail.** MEM ADV and BRA ADV never ran to
  completion because the log overflowed. → Fix the three known defects first,
  then re-run; if new failures identify documented behavior, extend this change's
  delta rather than special-casing the ROM.
- **Display output is unverified.** No run has reached GPU init. → After the CPU
  fixes, verify the window shows the menu; a GPU defect would be a separate
  change.
- **Boot delay.** The BIOS needs roughly 5-8M emulated steps to reach the hook,
  a few seconds at current speed. → Acceptable for a test ROM; the frontend
  presents frames meanwhile.
- **Undocumented branch behavior is inferred.** The `rt & 1` / `rt & 1E`
  decomposition comes from reference-emulator behavior plus the ROM's own
  expectations, not from `ps1_docs`. → The ROM's BRA ADV group is the acceptance
  check; if it disagrees, revisit D3.
- **PRID change alters ROM paths.** With PRID 2 the ROM may take a
  console-specific branch instead of the "running in emulator" branch. → Verify
  the full run still reaches `All tests done`; revert to 0 only if PRID 2 causes a
  behavior the ROM cannot handle.

## Open Questions

- Whether the ROM's on-screen results are correct once it runs. Resolved by
  inspection after the CPU fixes; does not change the approach.
