# LLDB verification notes

Date: 2026-11-25. Host: Windows, LLVM 23.1.6 (`lldb.exe` needs the uv Python
directory on `PATH`, otherwise it crashes while loading `python3.dll`).

## Headless attach

```text
psx2 --headless --exe roms/tests/bin/cpu/cop.exe --debug-server 12345 --debug-wait
debug: listening on 127.0.0.1:12345
debug: waiting for a client
sideloaded EXE at entry 80011bf8 (video NTSC)
```

```text
(lldb) gdb-remote 127.0.0.1:12345
Process 1 stopped
* thread #1, stop reason = signal SIGTRAP
      frame #0: 0x80011bf8
```

`register read` printed `r0`..`r31`, `lo`, `hi`, `pc`, the five CP0 registers,
and all 64 GTE registers. The target advertised `mipsel`, 32-bit, little-endian.

## Register and memory checks

```text
(lldb) register write r4 0x12345678
(lldb) register read r4                  r4 = 0x12345678
(lldb) register write r0 0xFFFFFFFF
(lldb) register read r0                  r0 = 0x00000000
(lldb) register write pc 0x80011bf8
(lldb) stepi
(lldb) register read pc                  pc = 0x80011bfc
(lldb) memory read -s1 -fx 0x00100000
(lldb) memory write -s4 0x00100000 0x11223344
(lldb) memory read -s4 -fx 0x00100000    0x11223344
(lldb) memory read -s4 -fx 0x1F801814    GPUSTAT 0x14802000
(lldb) memory read -s4 -fx 0xE0030000     GPU state block
(lldb) memory read -s4 -fx 0x20000000    error: memory read failed
```

State-block writes are rejected:

```text
(lldb) memory write -s4 0xE0030000 0x1
error: Memory write to 0xe0030000 failed
```

VRAM and SPU RAM writes work:

```text
(lldb) memory write -s2 0xF0000000 0x1234
(lldb) memory read -s2 -fx -c1 0xF0000000    0x1234
(lldb) memory write -s2 0xF1000000 0x5678
(lldb) memory read -s2 -fx -c1 0xF1000000    0x5678
```

## Breakpoints, stepping, detach

```text
(lldb) breakpoint set --address 0x80011c18
(lldb) continue
Process 1 stopped
* thread #1, stop reason = breakpoint 1.1
      frame #0: 0x80011c18
(lldb) stepi
      frame #0: 0x80011c1c
(lldb) breakpoint delete 1
(lldb) breakpoint set --address 0x80011c20
(lldb) continue
      frame #0: 0x80011c20
(lldb) detach
Process 1 detached
```

## Monitor commands

```text
(lldb) process plugin packet monitor "fields gpu.status"
 gpu.status offset=8 size=4 value=0x14802000 dma_direction=off dma_ready=1 ...
(lldb) process plugin packet monitor "fields spu.voice[3]"
 spu.voice[3].pitch_reg offset=1600 size=2 value=0x0
 ...
(lldb) process plugin packet monitor "fields timers.channel[0].mode"
 timers.channel[0].mode offset=2 size=2 value=0x0 sync_mode=free_run ...
(lldb) process plugin packet monitor "gpu"
 ... gpu.status ... gpu.draw_area_left ...
response: OK
```

The same command shape was run for `timers`, `dma`, `irq`, `spu`, `cdrom`,
`mdec`, `sio0`, `disc`, `gte`, `bus`, `cache`, and `machine`; each returned
decoded top-level fields and `response: OK`.

## Raw protocol checks

A small loopback client confirmed:

- `QStartNoAckMode` returns `OK`.
- `?` returns `T05thread:1;`.
- Sending `c`, then raw `0x03`, returns `T02thread:1;` (interrupt).
- Closing a client during `c` and reconnecting reports a stopped target.
- A second connection made while the first is attached is closed; the first
  session remains live.

## Windowed run

The same attach/step/detach sequence worked with a windowed `psx2` (no
`--headless`); the debug loop runs on the emulation worker.

## Entry stop

`--break-at-entry` with a host PS-EXE stopped at `0x80011bf8`. A disc boot arms
the first main-RAM instruction, because the BIOS shell loads the executable and
there is no host PS-EXE header to read.

## Known limitation

This Windows LLDB build has no MIPS disassembler or MIPS ABI plugin. Register,
memory, breakpoint, step, and monitor workflows work; `disassemble` does not.
