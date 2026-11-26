# Verification

## 1. Foundations: bus partial writes and CPU exceptions

### Build

```powershell
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
cmake --build --preset x64-windows-rel --target psx2 psx2_dbg psx2_test psx2_test_cpu psx2_test_peterlemon
```

All five targets built.

### Task 1.1: on-die partial-word writes

Guest code injected through `psx2_dbg` (so the `sb` carries a non-zero upper
GPR, which the CLI's `write` cannot express):

```asm
lui   t0, 1F80h
ori   t0, t0, 10F0h
lui   t1, AABBh
ori   t1, t1, CCDDh
sb    t1, 1(t0)
nop
```

`read 0x1F8010F0 4` returned `00ddccbb`, i.e. DPCR `BBCCDD00h`, matching
`ps1_docs/system/partialwordwrites.md` (`sb +1` drives `src << 8` and the
register latches the whole word). The old code produced `0000dd00`.

### Task 1.2: GTE command at an interrupt

```powershell
psx2_test_cpu --bios roms/SCPH1001.BIN --manifest roms/tests/cpu_tests.txt gte-test-all
psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt
```

`[gte-test-all] PASS`; PeterLemon `29 ran, 29 passed`.

### Task 1.3: COP0 garbage registers and CE

```powershell
psx2_test_cpu --bios roms/SCPH1001.BIN --manifest roms/tests/cpu_tests.txt cop
```

`[cop] PASS`. Guest `mtc0 t0,$16` with `t0=12345678h` then
`fields cpu.cop0[16]` returned `0x12345678`; `fields cpu.gte.v[0]` stayed
`0x0`, so the write no longer lands in the GTE.

### Task 1.4: group regression

```powershell
ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure
```

`100% tests passed` (16/16), including `psx2_base`, `psx2_jaczekanski_cpu`,
`psx2_peterlemon_cpu`, `psx2_amidog_cpu`, the GPU runner, and the SPU suites.

### Discrepancy recorded

`ps1_docs/cpu/cpuspecifications.md` says `lwc0`/`swc0` always raise Coprocessor
Unusable, but `testSwc0Enabled` in the JaCzekanski conformance ROM observes no
exception with COP0 enabled. The implementation follows the ROM; the CPU delta
and `design.md` record the conflict.
