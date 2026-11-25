# Verification

All commands run from the repository root on Windows with the `x64-windows`
binaries. Nothing in `src/` changed; this record exists to show that the PAL
failure is in the ROM image.

## 1. First fault

```powershell
$dbg = '.\out\build\x64-windows\src\v2\psx2_dbg.exe'
# psx2.exe --headless "roms/SCPH5502.BIN" --debug-json 0 --debug-wait
& $dbg --connect "127.0.0.1:$port" --json bp add 0x8005A2F4
& $dbg --connect "127.0.0.1:$port" --json run --max-cycles 150000000 --timeout-ms 90000
& $dbg --connect "127.0.0.1:$port" --json regs
& $dbg --connect "127.0.0.1:$port" --json read 0x8005A2F0 16
& $dbg --connect "127.0.0.1:$port" --json read 0x300 4
& $dbg --connect "127.0.0.1:$port" --json step 1
& $dbg --connect "127.0.0.1:$port" --json regs --full
```

Results:

- Stop: `{"reason":"breakpoint","pc":"0x8005A2F4","cycles_run":82747642,"frames":146,"breakpoint":1}`
- Registers at the fault: `ra=0x80030010`, `sp=0x801FFDC8`, `v0=v1=0x80030000`,
  `gp=0xA0010FF0`, `k0=0xBFC0193C`, `t1=0x1E988`.
- Words: `0x8005A2F0 = 0x83FE5689` (`lb $fp, 0x5689($ra)`, valid),
  `0x8005A2F4 = 0x0053DE3E` (undefined SPECIAL function).
- A0 table entry: `0x300 = 0xBFC0D8E0` (the A0(0x40) stub).
- After `step 1`: `PC=0x80000080`, `CAUSE=0x28` (RI, `BD=0`),
  `EPC=0x8005A2F4`, `BadVAddr=0`.

So the CPU reports the executed instruction, enters the exception vector, and
only the later A0(40h) path self-jumps. Exception reporting is correct.

## 2. Copy is byte-exact and linear

```powershell
& $dbg --connect ... --json read 0x800468FD 333571 --file ram_kernel.bin
```

- `ram_kernel.bin` compared against `roms/SCPH5502.BIN` at `0x2E8FD`:
  **15 mismatches out of 333571**, all at `0x80097FF0..0x80097FFF` (the last 15
  bytes of the destination, outside the copied length).
- Root cause of the delta: the boot copy is
  `memcpy(dst=0x80030000, src=0xBFC18000, len=0x67FF0)`, so
  `0x80030000 + 0x67FF0 = 0x80097FF0` is the true end. Both
  `0x80030000 - 0xBFC18000` and `0x800468FD - 0xBFC2E8FD` are `0x80018000`.
- `0x80030000..0x8003003F` equals `roms/SCPH5502.BIN[0x18000..0x1803F]`, and
  `0x8005A2E0..0x8005A33F` equals the file at `0x422E0..0x4233F`.

## 3. Where the call comes from

```powershell
& $dbg --connect ... --json trace last-pcs 256
& $dbg --connect ... --json disas 0xBFC01A40 24
& $dbg --connect ... --json disas 0xBFC07000 24
& $dbg --connect ... --json disas 0xBFC02B50 16
```

- PC ring tail: `0xBFC019B0..0xBFC01A58` (cache flush / cache control
  `0x1E988`), `0xBFC0701C..0xBFC07028`, `0x80030000..0x8003000C`,
  `0x8005A2F0`.
- `0xBFC06FF0` sets `a0=0x80030000`, `a1=0xBFC18000`, `a2=0x67FF0`, calls the
  byte-copy `0xBFC02B50`, flushes the cache via `0xBFC01920`, then
  `jalr $t6` with `t6=0x80030000`.
- The shell stub at `0x80030000` is
  `addiu sp`/`sw ra`/`jal 0x8005A2F0`. The same stub calls `0x80068D00` in
  `SCPH-102B.BIN` and `0x8005A8D0` in `SCPH1001.BIN`; both targets are MIPS
  code there.

## 4. The image is a known bad dump

```powershell
Get-FileHash roms\SCPH5502.BIN -Algorithm MD5
```

- `roms/SCPH5502.BIN` = `e56ec1b027e2fe8a49217d9678f7f6bb` (CRC32 `4d9e7c86`).
  TOSEC names this image `... (Sony)[b].bin` and `psx-bios-package` lists it in
  `CORRUPT_ROMS`; both map it to the reference hash
  `32736f17079d0b2b7024407c39bd3050` (CRC32 `d786f0b9`, `ps-30e`).
- `roms/SCPH1001.BIN` = `924e392ed05558ffdb115408c263dccf` (reference).
- `roms/SCPH-102B.BIN` = `de93caec13d1a141a40a79f5c86168d6` (works).

Dump at `0xBFC422E0` (mapped to `0x8005A2E0`):

```text
76 06 9A D8 10 00 00 50 9A DE 10 00 00 89 46 FC 89 56 FE 83 3E DE 53 00
74 20 FF 76 FE 50 66 FF 76 06 6A FF 1E 68 9D 54 1E 68 A0 54 6A 00 FF 36
```

This is 16-bit x86 (`mov [bp-4], ax`, `cmp word [0x53DE], 0`, `push ds`,
`call far`), not MIPS. A per-4 KiB plausibility profile of the image shows the
boot region (`0x0..0x18000`) and the first part of the shell image
(`0x18000..0x40000`) at about 99% plausible MIPS words, while
`0x40000..0x80000` falls to 12-70%.

## 5. Genuine PAL BIOS boots and starts Rayman

```powershell
.\out\build\x64-windows\src\v2\psx2.exe --headless --no-audio `
  --cd "C:\Users\Elias\Downloads\Rayman (Europe) (En,Fr,De)\Rayman (Europe) (En,Fr,De).cue" `
  --debug-json 0 --debug-wait roms/SCPH-102B.BIN
```

Console output:

```text
PS-X Realtime Kernel Ver.2.5
KERNEL SETUP!
...
System ROM Version 4.5 05/25/00 E
BOOTSTRAP LOADER Type C Ver 2.1   03-JUL-1994
setup file    : cdrom:SYSTEM.CNF;1
BOOT =	cdrom:\SLES_000.49;1
EXEC:PC0(801aa610)  T_ADDR(80123000)  T_SIZE(000ac000)
Execute !
PS-X Control PAD Driver  Ver 3.0
VSync: timeout
...
```

`SLES_000.49` is Rayman's boot executable, so the PAL boot, disc boot, and
executable load all work. The remaining `VSync: timeout` loop is the separate
VBlank investigation.

## 6. Regression state

No `src/` change was made. Both suites were still re-run on the final tree:

```powershell
ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure
.\out\build\x64-windows\src\v2\psx2_test_peterlemon.exe --manifest roms/tests/peterlemon_cpu_tests.txt
```

- `ctest`: 16/16 passed (88.66 s).
- PeterLemon: `summary: 29 ran, 29 passed, 0 failed`.
