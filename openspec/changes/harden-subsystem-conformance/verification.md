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

## 2. SPU

### Task 2.1: 64-bit mix

The mixer now accumulates the 24-voice sum and main-volume product in `s64`
and saturates once at the output (`src/v2/spu.cpp`). The audio manifest was run
with `--dump-wav`:

```powershell
psx2_test_spu --bios roms/SCPH1001.BIN --manifest roms/tests/spu_audio_tests.txt --dump-wav <dir>
```

All three tests pass; peaks are 6438, 7324, and 20884 with `clipped=0`, so the
in-tree captures do not reach the overflow condition. The change is therefore
verified by the widened arithmetic and the suite, not by a full-volume capture;
record one if a loud multi-voice ROM is added.

### Task 2.2: rate 7Fh and negative-phase sweep

Through `psx2_dbg`, voice 0 was keyed on, set to direct volume `0800h`, then
swept with `9000h` (bit 15 set, phase inverted, increase). After 4,000 cycles
`read 0x1F801E00 2` returned `0080` (`VOLXL = -8000h`), the documented negative
saturation. With `ADSR1 = 7F00h`, a keyed-on voice whose `ENVX` was forced to
`1000h` still read `1000h` after 34,000,000 cycles (~44,000 samples), so the
all-ones rate neither steps nor saturates.

### Task 2.3: interrupt source 9

With `SPUCNT = C050h` (enable, unmute, IRQ enable, manual write), `TSA = 0`, and
one FIFO halfword, `fields spu.irq` read `0x1`, `STATX` read `0050h`
(bit 6 set), and `I_STAT` read `0200h` (bit 9). Writing `SPUCNT = C010h`
cleared the latch (`irq=0`), and acknowledging `I_STAT` cleared bit 9.

### Task 2.4: CD input advance and idle modulator

The CD source is now pulled every output frame and I2SA gates only the mix; a
non-playing voice writes zero to `out`. Covered by the SPU suite; a CD-DA
position capture was not produced in this session.

### Task 2.5: group regression

`ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`:
`100% tests passed` (16/16), including all three SPU suites.

## 3. GPU

All checks were driven through `psx2_dbg` writes to `1F801810`/`1F801814` and
`vram rect` reads.

### Task 3.1: GP1(01) aborts an upload

After `GP0(A0)` with a 16x16 size, `GP1(01)`, then `GP0(02)` fill red, the
pixels at `(0,0)` read 31 (`001Fh`), so the fill executed instead of being
eaten as upload data.

### Task 3.2: mask on transfers

With set-mask enabled, a one-pixel `GP0(A0)` upload read back `801Fh`
(bit 15 set). With check-mask enabled, a second upload over that pixel was
skipped and the pixel stayed `801Fh`.

### Task 3.3: status during an upload

With `GP1(04)` direction 2 and a 16x16 `GP0(A0)` waiting for data, GPUSTAT read
`52802000h`: DMD=2, WFEP=1, DREQ=1, IDLE=0.

### Task 3.4: GP1 decode

`GP0(E5)` set the draw offset to `(5,0)`. `GP1(10h,05h)` + GPUREAD returned
`00000005h`; writing `GP1(40h)` and repeating the query still returned
`00000005h`, so the command no longer aliases to a soft reset.

### Task 3.5: semi-transparent line

A blue `GP0(02)` fill followed by `GP0(42)` red line from `(0,0)` to `(15,0)`
produced `3C01h` at `(0,0)` instead of opaque red `001Fh`. The value matches
mode 0 blending with the dither offset at `(0,0)`.

### Task 3.6: group regression

`psx2_base` and `psx2_gpu` pass, and the full
`ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` reports
`100% tests passed` (16/16).

## 4. CD-ROM (partial)

### Task 4.1: Play uses the pending Setloc and seeks

`test_cdda_playback` now asserts the Play acknowledge reports seeking, that
`cdrom_step(CDROM_SEEK_CYCLES)` completes the seek and starts playing, and that
`Play` with no track after `Setloc 00:02:11` starts at LBA 11.

### Task 4.2: CDDA is Setmode bit 0

`test_cdrom_command_edges` now proves that `Setmode 80h` alone leaves audio
reads failing with `40h`, while `Setmode 01h` lets the read proceed.

### Task 4.3: read continuation and location

`test_cdrom_command_edges` completes the implicit ReadN seek, sends a second
`ReadN` with no new `Setloc`, and asserts the drive stays reading without a new
seek. `GetlocL` now uses `position_lba` when no sector has been decoded and
rejects an explicit seek; `GetlocP` uses the newest decoded sector and rejects
a spun-down drive. The `GetlocL`-after-ReadN-ACK path is implemented but not
separately asserted by a test.

### Task 4.5: GetQ

`test_cdrom_command_edges` sends `GetQ` for ADR=1, point=02h on a two-track
disc, checks the acknowledge/complete split, the `10h` ADR/control byte, the
point, index 1, the lead-in MSF `00:04:00`, and the zero peak byte.

### Task 4.4: XA-ADPCM decode

`test_cdrom_xa_decode` builds a stereo 37.8 kHz 4-bit real-time sector with
nibble `1` and shift 0, reads it with `Setmode 40h`, and checks that the sector
decodes (`xa_active`), `ADPBUSY` is set, no data-ready cause is posted, and the
first resampled frame is `4096`. The decoder follows
`ps1_docs/cdr/cdromformat.md` (18 portions, four blocks, four filters, 4-bit
nibbles) and linearly resamples to 44.1 kHz; 8-bit XA and emphasis are not
modelled.

### Task 4.6: 2336-byte cues and INDEX 00 pregaps

`test_disc_cue` now parses `MODE2/2336`, reads a sector, and verifies the loader
restores the 12 sync bytes with `data_offset` 24. `disc_track_at` includes the
INDEX 00 region, so a per-track pregap reads from the next track's file and
`disc_position` reports index 0 for it.

### Task 4.7: disc boot

Image: `C:\Users\Elias\Downloads\Rayman (Europe) (En,Fr,De)\Rayman (Europe)
(En,Fr,De).cue` (51 per-track files, Track 01 `MODE2/2352`, Tracks 02-51
`AUDIO`), BIOS `roms/SCPH-102B.BIN` (Europe).

```powershell
psx2 --headless --cd "<cue>" --trace-cd --debug-json 12402 --debug-wait roms/SCPH-102B.BIN
psx2_dbg --connect 127.0.0.1:12402 run --max-cycles 2500000000 --max-frames 2500 --timeout-ms 900000
```

The trace shows `Test(20h)`, `Nop`, `GetID` (`SCEE`), `ReadTOC`, license reads
at `Setloc 00:02:04`/`00:02:05`, the shell `Init`, the SYSTEM.CNF directory
reads (`00:02:16`, `00:02:18`, `00:02:22`..`00:02:25`), a second
`ReadTOC`/`GetID`/`Init`, and the game's own data reads from `00:08:10`,
`04:01:06`, `04:02:55`, `04:07:38` onward up to sector 18502. No INT5 or
`40h`/`80h` errors appear.

The run stopped on the wall-clock timeout at frame 2160, PC `801B7FC4` (loaded
game RAM, not the BIOS), and the screenshot is 320x256:
`out/evidence/rayman-final.png`. It shows Rayman's "PLEASE INSERT A STANDARD
SONY PLAYSTATION CONTROLLER INTO PORT 1" screen, which is the game's first
rendered frame. The controller prompt is the known pad-init issue tracked by
`fix-card-pad-init`, not a disc-path failure.


## 7. Cleanup

### Task 7.4: deliberate limitations

`design.md` now has a "Deliberate non-goals" section recording the timer
`GATM` 0/2 omission, expansion relocation/DMA5, SPU reverb and capture buffers,
4-bit-only XA, and the remaining low-severity polish.

### Task 7.5: amidog coverage

The amidog ROM is already wired through its own manifest
(`roms/tests/amidog_cpu_tests.txt`) and the `psx2_amidog_cpu` ctest target, which
passes. `roms/tests/cpu_tests.txt` now points at that manifest instead of
duplicating the entry, because the ROM needs a larger per-test budget than the
shared manifest supplies.



## 5. SIO and memory cards

### Task 5.1: TXEN gate

`test_sio0_registers` writes DR after a reset and observes no exchange, then
sets `CTRL.TXEN` and observes the `FFh` reply. The same test keeps the existing
transfer, reset, mode/ctrl/baud, and status coverage.

### Task 5.2: unsupported card command

`memory_card.cpp` sets `ack = false` on the unsupported-command reply, so the
flag byte is clocked out and the packet ends. `psx2_base` passes with the
existing bad-command coverage.

### Task 5.3: host card image

`MachineConfig` now carries `Str card_path[2]` and `card_present[2]`;
`machine_create` loads a 128 KiB image when the path exists and formats
otherwise, and `machine_save_cards` writes it back. The CLI exposes
`--card0 PATH` and `--card1 PATH`, and `main` saves on exit.
`test_memory_card_image` writes a pattern into sector 5, saves, reloads in a
new machine, and checks the byte and the file.

### Task 5.4: independent ports

`test_sio0_registers` selects port 2 with `CTRL.13`, checks an empty slot times
out with `FFh` and no `/ACK`, then attaches a card and checks its address byte
is acknowledged.

### Task 5.5: group regression

`psx2`, `psx2_dbg`, `psx2_test`, and `psx2_test_cpu` build; the full
`ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` reports
`100% tests passed` (16/16).

## 6. Expansion port

### Task 6.1: width-filled open bus

`psx2_dbg` reads returned `ff`, `ffff`, and `ffffffff` for 8-, 16-, and 32-bit
accesses to `1F000000h`, plus `ffffffff` for a 32-bit read of `BFA00000h`.
Writes remain discarded.

### Task 6.2: boot independence

The BIOS boots to the sideloaded `cop.exe` with the inert expansion regions
(`psx2_test_cpu ... cop` passes). The disc-boot path is covered by the Rayman
run in task 4.7.

## 7. Cleanup and low-severity items

### Task 7.1: low GPU items

`GPUREAD` applies the access width, a VRAM read clears the GP1(10) info latch,
GP1(09) is latched, GP0(E1) DFE=0 skips rows whose parity matches GPUSTAT.31 in
480i, and an odd-width upload row holds the halfword that starts the next row
until the next word or GP1(01). `psx2_test_gpu --manifest
roms/tests/gpu_tests.txt` and `psx2_test` pass; the full ctest run is 16/16.

### Task 7.2: low CD items

`Play` emits the Setmode bit 2 report packet (status, track, index, absolute MSF,
peak) every ten sectors, `GetlocP` reports the head sector during a read and
fails only while spun down, `GetlocL` also checks the motor, a CHPRST resets the
decoder registers and buffers without stopping the motor or an active read, and
a plain `.iso` loads as a Mode 1 track. New cases: `test_cdrom_play_report`,
the mid-read `GetlocP` check, the CHPRST motor/position check, and the ISO mode
assertion. CD tests pass inside `psx2_test`; a full `--trace-cd` session is not
needed for these state-only paths.

### Task 7.3: low CPU/GTE/MDEC items

CAUSE bits 8-9 drive the software interrupt lines and are the only writable
CAUSE bits; SR bits 8-9 mask them. An exception in a delay slot records
CAUSE.BT from the branch that was taken. MTC2 to MAC0/MAC3 updates the 64-bit
intermediates used by the next command. MDEC status bit 30 reports the 32-word
data-in FIFO full (or the last word received). Verification:
`psx2_test_cpu --bios roms/SCPH1001.BIN --manifest roms/tests/cpu_tests.txt`
reports `3 ran, 3 passed` (`cop`, `code-in-io`, `gte-test-all`), and PeterLemon
reports `29 ran, 29 passed`.

### Task 7.6: spec/doc reconciliation

- SPU enable and mute now explicitly gate voices only; the CD path follows I2SA.
- GPU bit 13 keeps the held flag in 240p and the active field in 480i, changing
  at the field boundary; the documented intra-field `Y2`-relative transition is
  recorded as not modelled. An out-of-range `Y2` keeps one field-boundary IRQ0
  even though the documentation reports none, so VBlank-waiting software cannot
  hang.
- CD `RESULT` pads to 16 bytes and repeats the response, a partial `HCLRCTL`
  clear can leave a different INT value visible, `GetID` reports the live drive
  status and spins the drive up, and CHPRST no longer stops an active read or
  the motor.
- The expansion windows are all-ones open bus; the documentation's rows do not
  specify the undriven value, so the delta spec records all-ones.

`openspec validate --all` passes, and the full `ctest -R psx2` run reports
16/16 with the PeterLemon manifest at 29/29.






