# Verification

Commands were run from `D:\source\psx` with the MSVC developer environment
(`vcvars64.bat`). The BIOS is `roms/SCPH-102B.BIN` (PAL); the disc is
`C:\Users\Elias\Downloads\Rayman (Europe) (En,Fr,De)\Rayman (Europe) (En,Fr,De).cue`.

## Build and tests

```powershell
cmake --build --preset x64-windows-rel
ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure
```

Result: all targets built; `100% tests passed out of 16` in 108.40 s,
including `psx2_jaczekanski_cpu`, `psx2_peterlemon_cpu`, `psx2_gpu`,
`psx2_amidog_cpu`, and the three SPU tests.

```powershell
psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt
```

Result: `summary: 29 ran, 29 passed, 0 failed`.

## Register probes

Server: `psx2 --headless --no-audio --debug-json 127.0.0.1:12345 --debug-wait roms\SCPH-102B.BIN`

### Memory control (tasks 2.1-2.3)

`read 0x1F801000 36` after reset:

```text
0000001f 0020801f 3f241300 22300000 3f241300 e1310920 43080200 77070700 25110300
```

which decodes to `DEV0_ADDR=1F000000h`, `DEV8_ADDR=1F802000h`, delay/size
`0013243Fh`, `00003022h`, `0013243Fh`, `200931E1h`, `00020843h`, `00070777h`,
and `COM_DELAY=00031125h`.

`1FC00000h` reads `1300083c`. With `DEV2` size 22 (`write 0x1F801010 3F241600`)
`1FF00000h` also reads `1300083c`; with size 19 the same read fails with
`address_unmapped`.

`write 0x1F801008 FFFFFFFF` then `read 0x1F801008 4` returns `ffffffbf`
(bit 30 cleared, all other bits set).

### Locked ranges (task 2.4)

- `read 0x1F801140 1` -> `address_unmapped`.
- `write 0x1F801078 00000000` -> `write_failed`.
- `read 0x1F801070 2` and `read 0x1F801100 2` still return register data.
- `read 0x1F8010F8 4` and `write 0x1F8010F8 00000000` succeed with no fault.

### SIO1 (tasks 1.1-1.3)

After reset `read 0x1F801050 16`:

```text
0000 0000 0501 0000 0000 0000 0000 0000
```

so `SR = 0105h` (TXRDY, TXU, CTS; RXRDY clear) with no IRQ bit. After writing
MR `1234h`, CR `0401h` (TXEN|TXIEN), internal `ABCDh`, and BR `0088h`:

```text
0000 0000 0503 0000 3412 0104 cdab 8800
```

`SR = 0305h` (IRQ bit set) and all four written registers read back. Reading
`I_STAT` after a step returns `0100h` (source 8). Writing CR `0411h`
(TXIEN|ERRRST) clears the SIO1 request but leaves `I_STAT` set; acknowledging
`I_STAT` clears it; writing CR `0400h` then `0401h` re-arms the request and the
next step sets `I_STAT` bit 8 again. SIO0's block still reads `DR=FFh`,
`SR=0005h` and is unaffected.

### DMA (tasks 4.1-4.3)

- `write 0x1F8010F0 DDCCBBAA` then `read 0x1F8010F0 4` -> `ddccbbaa`; restoring
  the reset value reads `21436507`.
- `write 0x1F8010AC 78563412` then reading `0x1F8010A8` and `0x1F8010AC` both
  return `78563412`.
- D3 SyncMode 0: after `MADR=00100000h`, `BCR=00000200h`, and a start written
  through `1F8010BCh`, one step leaves `MADR=00100000h`, `BCR=00000200h`, and
  `CHCR=0`.
- D3 SyncMode 1: after `MADR=00100000h`, `BCR=00040002h` (4 blocks of 2 words),
  one step gives `MADR=00100020h`, `BCR=00000002h` (BA cleared), `CHCR=00000200h`.
- The updated `test_cdrom_dma` and `test_mdec_dma` checks pass, covering the
  burst `MADR`/`BCR` leave-alone and request-mode `MADR`/`BA` updates.

### Timers (tasks 5.1-5.2)

- Pulse mode: after writing `MODE=0018h`, reading `MODE` returns `0418h`
  (INTF=1).
- Toggle one-shot (`MODE=0098h`, target 1): after 216 cycles `MODE` reads
  `0898h` (INTF=0, EQUF=1) and `I_STAT` has bit 4 set.
- Toggle repeat (target 256): after the first compare `MODE=08D8h` and bit 4 is
  set; after acknowledging and running to the second compare `MODE=0CD8h`
  (INTF=1) with bit 4 clear.
- Timer 0 `GATM=1`: 10017 cycles produce `COUNT=0510h` (1296), i.e. the last
  hblank reset it; free-run produced `COUNT=0402h` after 1026 cycles.
- Timer 1 `GATM=3`: `COUNT` stays `1234h` for 1026 cycles, then after a field
  boundary reads `04F9h` with `OVFF` set.
- Timer 2 `GATF/GATM=0`: `COUNT` stays `0100h` after 1020 cycles; with
  `GATF/GATM=1` it reads `0518h` after 1021 cycles.

### Interrupt latch (tasks 3.2-3.3)

- `GP0(1Fh)` then a step sets `I_STAT=0002h`.
- `GP1(02h)` then a step leaves `I_STAT=0002h` while `GPUSTAT` bit 24 clears
  (`14802000h`).
- Acknowledging bit 1 clears `I_STAT`; a new `GP0(1Fh)` sets it again.
- CD-ROM IRQ2 is covered by the updated `test_cdrom_causes`: after the drive
  cause is cleared the `I_STAT` bit stays set until the software acknowledge,
  and the acknowledge clears it. A live `psx2_dbg` CD command probe was not
  deterministic because the headless debug server resumes the machine between
  client commands.

## Boot set

### BIOS shell (tasks 1.4, 5.3)

`psx2 --headless --no-audio roms/SCPH-102B.BIN`, 12 s:

```text
PS-X Realtime Kernel Ver.2.5
KERNEL SETUP!
Configuration : EvCB 0x10  TCB 0x04
System ROM Version 4.5 05/25/00 E
ResetCallback: _96_remove ..
```

No interrupt storm, no timer or SIO regression.

### Disc title (tasks 1.4, 4.4, 6.3)

`psx2 --headless --no-audio --cd "<Rayman cue>" roms/SCPH-102B.BIN`, 25 s:

```text
disc boot: BIOS shell
System ROM Version 4.5 05/25/00 E
BOOTSTRAP LOADER Type C Ver 2.1   03-JUL-1994
setup file    : cdrom:SYSTEM.CNF;1
BOOT =  cdrom:\SLES_000.49;1
EXEC:PC0(801aa610)  T_ADDR(80123000)  T_SIZE(000ac000)
Execute !
PS-X Control PAD Driver  Ver 3.0
VSync: timeout
...
```

The disc read path still delivers `SYSTEM.CNF` and the boot executable, and the
pad driver loads. The `VSync: timeout` loop is the pre-existing blocker tracked
by `fix-vblank-event-dispatch` and `fix-card-pad-init`; it is unchanged by this
change.

## Notes and limitations

- The debug-state `cdrom.disc.present` field read zero even with a mounted disc
  while the boot log proves the disc is loaded. This is a debug-mirror quirk,
  not emulator behavior, and is outside this change.
- `GATM` 0 and 2 remain unimplemented as recorded in `design.md`; they need an
  hblank window from the GPU.
- No hardware unit tests were added, per `AGENTS.md`; the existing affected
  checks were updated and the register behavior was verified through
  `psx2_dbg` and the test ROMs.
