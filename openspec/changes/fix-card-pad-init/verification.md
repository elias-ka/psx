# Verification

## Build

```powershell
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_cpu psx2_test_peterlemon
```

All targets built.

## Regression

```powershell
psx2_test
psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt
ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure
```

`psx2_base: ok` (includes the formatted-card read, write, ID, and bad-checksum
cases); PeterLemon `29 ran, 29 passed`; `ctest` `100% tests passed` (16/16).

## Rayman boot

Image: `C:\Users\Elias\Downloads\Rayman (Europe) (En,Fr,De)\Rayman (Europe)
(En,Fr,De).cue`, BIOS `roms/SCPH-102B.BIN`.

```powershell
psx2 --headless --cd "<cue>" --debug-json 12403 --debug-wait roms/SCPH-102B.BIN
psx2_dbg --connect 127.0.0.1:12403 --json bp add 0x80004950
psx2_dbg --connect 127.0.0.1:12403 --json run --max-cycles 600000000 --max-frames 1000 --timeout-ms 600000
```

- Breakpoint `0x80004950` (BIOS pad-probe timeout): **0 hits**.
- Stop: frame 923, PC `0xBFC0918C` (the card-init scan), `sio0.rx = 0x47`,
  `irq_wait_cycles = 0`, `active = None`.
- A second run reached frame 1800 at PC `801B7F90`; `read 0xA001B9D0 24`
  returned `0043450e 00452d02 00481d8b 0048171b 0047460a 004a3f3d` (the table
  is no longer all zero), and the screenshot shows the anti-piracy warning.
- A third run reached frame 2441 at PC `801B7FC8`, 320x256, and the screenshot
  `out/evidence/rayman-pad-run3.png` shows Rayman's language-select screen
  (English/Français/Deutsch). The "PLEASE INSERT A STANDARD SONY PLAYSTATION
  CONTROLLER" screen does not appear.

## SIO0 request model

`sio0_step` counts `SIO0_TRANSFER_CYCLES` (1500) down in CPU cycles from each
acknowledged byte. `CTRL.4` clears `irq` but leaves a pending countdown, so the
kernel's stale acknowledge at ~400 cycles does not cancel the request. An
`I_STAT` bit-7 acknowledge does not complete the transfer; a raised request
stays sticky until `CTRL.4`, matching the `complete-sio0-pad-card` delta.
