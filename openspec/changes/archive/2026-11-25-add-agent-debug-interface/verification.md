# Verification record

## End-to-end agent session

Launched on an ephemeral port with the CPU test ROM:

```powershell
$psx2 = ".\out\build\x64-windows\src\v2\psx2.exe"
$dbg = ".\out\build\x64-windows\src\v2\psx2_dbg.exe"
$p = Start-Process -FilePath $psx2 -ArgumentList `
  '--headless','--exe','roms/tests/bin/cpu/cop.exe',`
  '--debug-json','0','--debug-wait','--break-at-entry' `
  -RedirectStandardOutput "$env:TEMP\psx2-agent.log" -PassThru
Start-Sleep -Milliseconds 800
$port = [int][regex]::Match((Get-Content "$env:TEMP\psx2-agent.log" |
  Select-String 'debug-ready'), '"port":(\d+)').Groups[1].Value
```

Ready line:

```json
{"event":"debug-ready","transport":"json","port":64239}
```

Commands and selected responses (every line parsed with
`ConvertFrom-Json`; 37 responses, 0 invalid, no ANSI escapes):

```text
> state
{"ok":true,"proto":1,"halted":true,"pc":"0x80011BF8","cycles":0,"frame":0,
 "scanline":0,"gpu_status":"0x14802000",
 "irq":{"stat":"0x00000000","mask":"0x00000000"}}

> regs
{"ok":true,"proto":1,"pc":"0x80011BF8", ..., "sp":"0x801FFFF0",
 "r29":"0x801FFFF0", "fp":"0x801FFFF0", "ra":"0x00000000", ...}

> read 0x80010000 16
{"ok":true,"proto":1,"addr":"0x80010000","len":16,
 "data":"00000000000000000000000000000000"}

> write 0x80010000 DEADBEEF
{"ok":true,"proto":1}

> read 0x80010000 4
{"ok":true,"proto":1,"addr":"0x80010000","len":4,"data":"deadbeef"}

> fields gpu.status
{"ok":true,"proto":1,"path":"gpu.status","fields":[{"path":"gpu.status",
 "offset":8,"size":4,"count":1,"category":"guest","kind":"scalar",
 "value":"0x14802000","decoded":"dma_direction=off;dma_ready=1;vram_ready=0;
 display_disabled=1;display_enabled=0;irq=0"}]}

> fields spu.voice[3].env_level
{"ok":true,"proto":1,"path":"spu.voice[3].env_level","fields":[{"path":
 "spu.voice[3].env_level","offset":1752,"size":2,"count":1,
 "category":"guest","kind":"scalar","value":"0x0"}]}

> snapshot save before
{"ok":true,"proto":1,"snapshot":{"name":"before","slot":0}}

> step 1
{"ok":true,"proto":1,"stop":{"reason":"step","pc":"0x80011BFC",
 "cycles_run":1,"frames":0}}

> snapshot save after
{"ok":true,"proto":1,"snapshot":{"name":"after","slot":1}}

> diff before after
{"ok":true,"proto":1,"diff":[{"path":"machine.device_cycles",
 "offset":20392,"size":4,"before":"00000000","after":"01000000"},
 {"path":"cpu.gpr[29]","offset":116,"size":4,"before":"F0FF1F80",
 "after":"D0FF1F80"},{"path":"cpu.pc","offset":464,"size":4,
 "before":"F81B0180","after":"FC1B0180"}, ...]}

> bp add 0x80011C18
{"ok":true,"proto":1,"breakpoint":{"id":2,"addr":"0x80011C18","hits":0,
 "enabled":true}}

> run --max-cycles 1000000 --timeout-ms 2000
{"ok":true,"proto":1,"stop":{"reason":"breakpoint","pc":"0x80011C18",
 "cycles_run":7,"frames":0,"breakpoint":2}}

> regs
{"ok":true,"proto":1,"pc":"0x80011C18", ..., "gp":"0x80020000",
 "sp":"0x801FFFD0", "fp":"0x801FFFF0", ...}

> disas 0x80011BF8 4
{"ok":true,"proto":1,"disas":[{"pc":"0x80011BF8","word":"0x27BDFFE0",
 "text":"addiu $sp, $sp, 0xFFFFFFE0"},{"pc":"0x80011BFC",
 "word":"0xAFB10014","text":"sw $s1, 20($sp)"}, ...]}

> timers
{"ok":true,"proto":1,"path":"timers","fields":[ ...,
 {"path":"timers.channel[0].counter","offset":0,"size":2,...,
 "value":"0x0"},{"path":"timers.channel[0].mode",...,
 "decoded":"sync_mode=free_run;reset_on_target=0;..."}, ...]}

> spu
{"ok":true,"proto":1,"path":"spu","fields":[...],"voices":[
 {"index":0,"pitch_reg":"0x0000","start_address":"0x0000",
 "adsr1_reg":"0x0000","adsr2_reg":"0x0000","env_level":"0x0000",
 "env_phase":0,"playing":0,"kon_pending":0,"kof_pending":0}, ...]}

> vram hash
{"ok":true,"proto":1,"vram":{"hash":"0x3965BF7A845D0383","bytes":1048576}}

> trace last-pcs 8
{"ok":true,"proto":1,"last_pcs":["0x80011BF8","0x80011BFC",
 "0x80011C00","0x80011C04","0x80011C08","0x80011C0C","0x80011C10",
 "0x80011C14"],"count":8,"dropped":0}

> screenshot --file C:\Users\Elias\AppData\Local\Temp\opencode\final.png
{"ok":true,"proto":1,"screenshot":{"path":"C:\\Users\\...\\final.png",
 "width":256,"height":240}}

> snapshot list
{"ok":true,"proto":1,"snapshots":[{"name":"before","slot":0},
 {"name":"after","slot":1}]}

> detach
{"ok":true,"proto":1}
```

## Bound and error checks

```text
> read 0x80000000 5000
{"ok":false,"proto":1,"error":{"code":"read_too_large",
 "message":"inline reads are limited to 4096 bytes",
 "hint":"add --file PATH or use a smaller count"}}

> read 0x50000000 4
{"ok":false,"proto":1,"error":{"code":"address_unmapped",
 "message":"read failed for that address","hint":""}}

> read 0x80000000 8192 --file <temp>\read.bin
{"ok":true,"proto":1,"addr":"0x80000000","len":8192,
 "file":"C:\\\\...\\\\read.bin"}          (8192-byte file on disk)

> read 0x1F801810 4
{"ok":true,"proto":1,"addr":"0x1F801810","len":4,"data":"00000000",
 "warning":"io read has side effects"}

> write 0xE0030008 DEADBEEF
{"ok":false,"proto":1,"error":{"code":"write_failed",
 "message":"write failed or target is read-only","hint":""}}

> snapshot save s5   (after four names)
{"ok":false,"proto":1,"error":{"code":"snapshot_limit",
 "message":"all snapshot slots are in use","hint":"drop one first"}}

> disas 0x80011BF8 100
{"ok":false,"proto":1,"error":{"code":"too_many",
 "message":"disassembly is limited to 64 instructions","hint":""}}

> vram rect 0 0 100 100
{"ok":false,"proto":1,"error":{"code":"rect_too_large",
 "message":"rectangle is limited to 4096 pixels","hint":""}}

> bogus
{"ok":false,"proto":1,"error":{"code":"unknown_command",
 "message":"unknown command","hint":"use help"}}

> fields nope
{"ok":false,"proto":1,"error":{"code":"path_not_found",
 "message":"no field matches that path",
 "hint":"use fields <subsystem> to list paths"}}

> fields spu.voice --depth 2
{"ok":false,"proto":1,"error":{"code":"response_too_large",
 "message":"response exceeded the 16384-byte limit",
 "hint":"reduce depth, count, or --limit"}}
```

`psx2_dbg` exits 0 for `ok:true`, 1 for these server errors, and 2 for usage
or connection failures.

## VRAM, screenshot, and trace

- `vram hash` changed from `0x3965BF7A845D0383` to
  `0xE4AE1ED9D9B9B409` after `write 0xF0000000 FFFF`.
- `vram dump` produced exactly 1,048,576 bytes.
- A PNG began with `89 50 4E 47 0D 0A 1A 0A`, was 256x240, and its hash changed
  after enabling display (`write 0x1F801814 00000003`) and changing VRAM.
- Device trace after a 20,000,000-cycle BIOS run (20M/15s bound) contained
  entries such as `timer offset=4 write=true value=0x00000000` at
  `pc=0x00001598`; `--region gpu` filtered them out. `dropped` was reported.

## Agent and LLDB agreement

Agent at the entry breakpoint (`--break-at-entry`):

```text
pc 0x80011BF8
sp 0x801FFFF0
fp 0x801FFFF0
gp 0x00000000
gpu.status offset=8 value=0x14802000
timers.channel[0].counter offset=0 value=0x0
interrupts.status offset=0 value=0x0
interrupts.mask offset=4 value=0x0
spu.voice[3].env_level offset=1752 value=0x0
cdrom.position_lba offset=6316 value=0x0
memory 0x80010000: 00000000 00000000 00000000 00000000
state block 0xE0030008: 0x14802000
```

LLDB at the same stop:

```text
(lldb) register read pc r29 r30 r28 r31
   pc = 0x80011bf8
  r29 = 0x801ffff0
  r30 = 0x801ffff0
  r28 = 0x00000000
  r31 = 0x00000000
(lldb) memory read -s4 -fx -c4 0x80010000
0x80010000: 0x00000000 0x00000000 0x00000000 0x00000000
(lldb) memory read -s4 -fx -c1 0xE0030008
0xe0030008: 0x14802000
(lldb) process plugin packet monitor "fields gpu.status"
 gpu.status offset=8 size=4 value=0x14802000 ...
(lldb) process plugin packet monitor "fields spu.voice[3].env_level"
 spu.voice[3].env_level offset=1752 size=2 value=0x0
(lldb) process plugin packet monitor "fields cdrom.position_lba"
 cdrom.position_lba offset=6316 size=4 value=0x0
```

The values match. LLDB monitor `disas 0x80011BF8 4` printed the same four
instructions as the agent `disas` reply.

## Session safety

- Two consecutive `state` requests with no run returned the same PC and cycle
  count.
- A second raw TCP client was accepted and immediately closed; the first
  session continued.
- Closing the client during `run --max-cycles 1000000000` halted the machine;
  a reconnect reported `halted:true` at the stop PC.
- `detach` returned `{"ok":true,"proto":1}` and left the machine running when
  it was not started with `--debug-wait`.

## Build and test

```powershell
cmake --build --preset x64-windows-rel --target psx2 psx2_dbg psx2_test psx2_test_cpu psx2_test_peterlemon
ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure
.\out\build\x64-windows\src\v2\psx2_test_peterlemon.exe --manifest roms\tests\peterlemon_cpu_tests.txt
```

Results:

- `ctest -R psx2`: 16/16 passed.
- PeterLemon: 29 ran, 29 passed, 0 failed.
- The agent session produced 37 JSON responses; `ConvertFrom-Json` accepted all
  37, and none contained ANSI escapes.
