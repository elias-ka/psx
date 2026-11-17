# Tasks

## 1. Harness: make large-output runs practical

- [x] 1.1 Replace the per-instruction full-buffer completion scan with an
      incremental scan cursor on `TestHarness`, keeping `marker_length - 1`
      bytes of overlap. Verify: `psx2_test_cpu --bios roms/SCPH1001.BIN
      --manifest <amidog manifest> --budget 8000000` runs in roughly the emulated
      time (seconds) instead of minutes, and still stops at the marker.
- [x] 1.2 Add a per-entry completion marker to `TestEntry` and parse an optional
      fourth `name | exe | log | marker` field, defaulting to `Done.`. Verify:
      the PeterLemon and JaCzekanski manifests (three fields) load and pass
      unchanged, and a four-field entry with `All tests done` stops there.
- [x] 1.3 Support forbidden expected-log lines prefixed with `!` in
      `harness_check_output`, alongside the existing required lines and `%` opt-out.
      Verify: an expected log with `!error` fails while the ROM still reports
      errors, and passes once group 3-5 fixes land; a required line still fails
      when missing.
- [x] 1.4 Rebuild `psx2_test_cpu` and `psx2_test_peterlemon` and confirm both
      existing suites still pass (`ctest --test-dir out/build/x64-windows -R
      psx2 --output-on-failure`).

## 2. Frontend: boot the BIOS before sideloading

- [x] 2.1 Move the sideload hook address and its predicate into one shared
      harness helper and have `harness_boot_bios` use it. Verify: `psx2_test_cpu`
      still reaches the hook and the amidog run starts.
- [x] 2.2 Defer `psx_exe_load` in `main.cpp` when a BIOS path is supplied, and
      load the PS-EXE when the CPU reaches the hook in both the headless and the
      windowed loop; report a boot-budget failure instead of running the EXE.
      Cite the sideload hook in the loader code. Verify: `psx2 --headless
      roms/SCPH1001.BIN --exe roms/tests/amidog/psxtest_cpu/psxtest_cpu.exe`
      prints the ROM's boot and test lines.
- [x] 2.3 Confirm the no-BIOS path is unchanged. Verify: `psx2 --exe
      roms/tests/PeterLemon-PSX/CPUTest/CPU/ADD/CPUADD.exe` still shows the PASS
      pixels, and `psx2_test_peterlemon --manifest
      roms/tests/peterlemon_cpu_tests.txt` still passes.
- [x] 2.4 Verify the windowed boot-then-sideload path presents frames during the
      BIOS boot and afterwards: `psx2 roms/SCPH1001.BIN --exe
      roms/tests/amidog/psxtest_cpu/psxtest_cpu.exe` shows the test's screen
      instead of a black window.

## 3. CPU: full `opcode 01h` branch family

- [x] 3.1 Replace the `REGIMM` table with one conditional-branch handler that
      selects the condition from `rt` bit 0, links when `(rt & 1Eh) == 10h`
      regardless of the branch outcome, and evaluates `rs` before linking. Cite
      `ps1_docs/cpu/cpuspecifications.md`. Verify: the amidog BRA group reports no
      `bltzal`/`bgezal` errors.
- [x] 3.2 Verify against the existing CPU suites: `psx2_test_peterlemon` stays
      green and the JaCzekanski CPU tests still pass.

## 4. CPU: cancel a pending load when a later write targets the register

- [x] 4.1 Add a per-step write mask to `Cpu`, set it from `set_gpr`, and skip the
      end-of-step pending-load commit for registers written during the same step.
      Cite the load-delay caution in `ps1_docs/cpu/cpuspecifications.md`. Verify:
      the amidog MEM DLY group reports no value errors and LWL+LWR pairs still
      compose correctly.
- [x] 4.2 Re-run the PeterLemon and JaCzekanski suites to confirm no regression
      in load-delay behavior.

## 5. CPU: exception SR stacking and PRID

- [x] 5.1 Change exception entry to shift the six SR mode bits
      (`(sr & 0x0F) << 2`) instead of OR-ing the old pair back in. Verify: the
      amidog `break` and `syscall` cases report no errors.
- [x] 5.2 Return the documented `00000002h` for COP0 PRID reads and ignore writes
      to it. Verify: the ROM prints `CPU 00000002` and still reaches the end of
      its run.
- [x] 5.3 Re-run the PeterLemon and JaCzekanski suites after both changes.

## 6. Close the loop: remaining groups and regression coverage

- [x] 6.1 Run the ROM to completion through the harness and triage MEM ADV, BRA ADV,
      and any group that was previously cut off by the 64 KiB output cap. Record
      any newly identified documented behavior in this change before coding it.
      Verify: the run reaches `All tests done` and every remaining error line is
      either fixed here or recorded as an explicit follow-up.
- [x] 6.2 Add `roms/tests/amidog_cpu_tests.txt` with a four-field entry and an
      expected log that requires `All tests done` and forbids `error`. Verify:
      `psx2_test_cpu --bios roms/SCPH1001.BIN --manifest
      roms/tests/amidog_cpu_tests.txt` passes and the captured length is below
      `TTY_CAPACITY` (no overflow).
- [x] 6.3 Register the amidog manifest in `src/v2/CMakeLists.txt` behind the same
      `EXISTS` guard used by the other ROM tests. Verify: `ctest --test-dir
      out/build/x64-windows -R psx2 --output-on-failure` runs the new test when
      the ROM is present and skips it when absent.
- [x] 6.4 Final integration check: rebuild `psx2 psx2_test psx2_test_cpu
      psx2_test_peterlemon psx2_test_gpu`, run the full `ctest -R psx2` suite, and
      confirm the windowed amidog run shows its results with no black window.

## Workflow follow-up

- Archive the change after review confirms the specs match implemented behavior.
