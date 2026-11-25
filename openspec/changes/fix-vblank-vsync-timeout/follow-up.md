# Follow-up: VBlank event delivery

The SIO0 acknowledge fix is working, but it does not resolve the Rayman VSync
stall. The remaining failure is VBlank event delivery.

## Evidence after the fix

- SIO0 completion is healthy. At a pad poll, the BIOS writes the address byte at
  cycle `142316979`, acknowledges old IRQ7 at `142317379`, and the next
  `I_STAT` read sees `0x81`; `sio0.irq=1`, `sio0.ack_level=1`, and
  `sio0.port[0].pad.phase=1`.
- The BIOS VBlank handler increment at `0x8005A5E0` is still never reached
  (`bp list` hits = 0 after multiple fields).
- The kernel VSync counter at `0x80079D9C` remains zero.
- The guest sits in the BIOS pad-init loop at `0xBFC09188` through
  `0xBFC091B0`, scanning `0xA001B9D0..0xA001B9EF`; those words remain zero.
  The pad driver is waiting for VBlank-driven status that never arrives.
- A real disc boot with `SCPH1001.BIN` no longer emits `VSync: timeout` by
  600M cycles, but it does not reach gameplay; it stops in the same pad-init
  loop.

## Recommended separate change

`fix-vblank-event-dispatch`

The new change should trace and fix why the BIOS VBlank handler at
`0x8005A5BC` (increment `0x8005A5E0`) is not dispatched after the pad driver
initializes:

- Follow the priority-1 VBlank wrapper at `0x18BC` and its `0x1B44` call.
- Inspect the `F2000003` event control block and the handler pointer at
  `0x800DFF40`.
- Determine whether the pad driver replaces the event handler or whether the
  emulator's interrupt/event ordering drops the dispatch.
- Keep the SIO0 ack fix from this change; do not reintroduce an `I_STAT` side
  effect or write BIOS kernel variables.

## Reproduction

```powershell
$psx2 = ".\out\build\x64-windows\src\v2\psx2.exe"
$dbg  = ".\out\build\x64-windows\src\v2\psx2_dbg.exe"
$cue  = "C:\Users\Elias\Downloads\Rayman (Europe) (En,Fr,De)\Rayman (Europe) (En,Fr,De).cue"

$p = Start-Process $psx2 -ArgumentList `
  "--headless `"roms/SCPH1001.BIN`" --cd `"$cue`" --debug-json 0 --debug-wait" `
  -RedirectStandardOutput "$env:TEMP\rayman-followup.log" -PassThru
$port = [int][regex]::Match(
  (Select-String "$env:TEMP\rayman-followup.log" -Pattern 'debug-ready').Line,
  '"port":(\d+)').Groups[1].Value

& $dbg --connect "127.0.0.1:$port" --json run --max-cycles 600000000 --timeout-ms 300000
& $dbg --connect "127.0.0.1:$port" --json bp add 0x8005A5E0
& $dbg --connect "127.0.0.1:$port" --json run --max-cycles 2000000 --timeout-ms 10000
& $dbg --connect "127.0.0.1:$port" --json bp list
& $dbg --connect "127.0.0.1:$port" --json read 0x80079D9C 4
& $dbg --connect "127.0.0.1:$port" --json read 0xA001B9D0 32
```
