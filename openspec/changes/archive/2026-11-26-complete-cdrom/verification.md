# Verification: complete-cdrom

Environment: Windows x64, release preset `x64-windows-rel`, genuine PAL
`roms/SCPH-102B.BIN`, Rayman (Europe) disc image. The debugger commands below
drive the controller through `psx2_dbg` while the machine is halted at the BIOS
entry, so responses are observed without guest interference.

## Command table and pickup (1.1, 1.2, 1.3, 3.1, 3.2, 3.3)

Bad `Setloc` parameter count (1.1):

```text
write 0x1F801800 00
write 0x1F801801 02        # Setloc with no parameters
run --max-cycles 60000     # HSTS = 0x98 (BUSYSTS set)
run --max-cycles 40000     # HSTS = 0x38 (BUSYSTS clear, RSLRRDY)
HINTSTS = 0xE5            # cause 5 = error
RESULT   = 01, 20         # status|error, incorrect number of parameters
```

Pickup with a disc mounted (1.2): `command_timer` is
`CDROM_COMMAND_CYCLES + CDROM_DISC_PICKUP_EXTRA = 84001` for a normal command
and `CDROM_INIT_CYCLES + CDROM_DISC_PICKUP_EXTRA = 114702` for `Init`.

- `Init`: `HSTS` still `0x98` after 100000 cycles, `0x38` after 120000.
- Normal command: `HSTS` still `0x98` after 60000 cycles, `0x38` after 100000.

The empty-drive case cannot be timed because the drive is inert without an
image (`emulator/cdrom`, "An empty drive keeps the device inert").

Replacement inherits the remaining pickup (1.3) and replaces the pending
command (3.1):

```text
ReadN (06), run 60000        # HSTS 0x98
params 00 02 00, Setloc (02)
run 30000                    # HSTS 0x38, cause 3 (ACK), no error
```

A full fresh pickup for `Setloc` would still have been counting at 90000, so the
acknowledge proves the remaining pickup was inherited and `Setloc` replaced
`ReadN`.

Refused direction (3.2):

```text
params 00 02 00, Setloc (02), run 60000
ReadN (06), run 30000        # Setloc still executes at 84001
                             # cause 5, RESULT 01, 20
```

`ReadN` posted nothing and the latched `Setloc` reported the cleared-parameter
error, as specified.

Queued causes survive a command write (3.3):

```text
ReadTOC (1E), run 90000      # cause 3 (ACK), completion queued
Nop (01)                     # written while the ACK is visible
clear ACK
run 4000                     # cause 2 (COMPLETE), RESULT 02
```

## Drive causes (2.1, 2.2, 2.3, 4.3)

```text
Setloc 00:02:00, ReadN, run 620000
```

- 2.1: `HINTSTS` is still 3 (ACK) after the first sector was decoded; the data
  cause stayed in the drive queue.
- 2.2: 1000 cycles after clearing the ACK, `HINTSTS` reads 0; after 3000 cycles
  it reads 1 (DATA). The observed gap is at least `CDROM_INTERRUPT_SPACING`.
- 2.3: with the DATA cause left visible for two sector periods, `position_lba`
  advanced two sectors and the single visible cause still reported DATA.
- 4.3: with `HINTMSK` bit 0 set, `cdrom.irq_line` reads 1 and `I_STAT` shows
  bit 2; clearing the mask drops the line to 0 while `HINTSTS` keeps cause 1.

## Acknowledge ordering (4.2)

```text
Init  -> ACK result 00, COMPLETE result 02
Stop  -> ACK result 02, COMPLETE result 00
```

Each command now reports the status before the transition on the acknowledge
and the status after it on the completion.

## Debug fields (5.1, 5.2)

`fields cdrom` reports the decoded command name and the new timers/queues:

```text
cdrom.command = 0x2 [command=Setloc]
cdrom.busy = 0x1
cdrom.command_timer = 0xF9FA
cdrom.command_pickup = 0x14821
cdrom.cause = 0x0 [cause=none]
cdrom.drive_pending_count = 0x0
cdrom.interrupt_spacing = 0x0
```

`read 0x1F801800 1` returns `0x98` in the same state, and
`trace device --region cd --limit 8` lists the register accesses. Both
documented commands in `docs/agent-debugging.md` run as written.

## Regression (6.1, 6.2)

- `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`:
  16/16 passed.
- `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`:
  29 ran, 29 passed.

Two existing cdrom checks encoded the pre-change behavior and were updated with
this change: `Init`'s acknowledge/completion statuses and the pickup timer with
a disc mounted.

## Disc boot (6.3) - blocker

Full disc boot on the genuine PAL BIOS now gets past the BIOS shell:

```text
disc boot: BIOS shell
PS-X Realtime Kernel Ver.2.5
System ROM Version 4.5 05/25/00 E
ResetCallback: _96_remove ..
System Controller ROM Version 95/07/24 c1
SetGraphDebug:level:1,type:0 reverse:0
```

The shell loads the game, the game initializes the controller (Test `20h`
response) and graphics, and frames advance past 1100
(`pc=0x801B7F10`, `cycles=713221526`, VRAM hash changes from
`0xA96777069D622325` to `0x916F226F460BE141`). The display still shows the
PlayStation license screen, and the log repeats `VSync: timeout`: the game's own
IRQ0 callback stops advancing after `PadInit`, which is the SIO0
`ChangeClearPAD` path tracked by `complete-sio0-pad-card`. The game's first
rendered frame therefore still depends on that change.
