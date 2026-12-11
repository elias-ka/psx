# Debugging slopstation with LLDB

slopstation can expose a GDB Remote Serial Protocol server. LLDB connects with
`gdb-remote`; GDB can use the same endpoint. The server is opt-in, binds to
localhost by default, and accepts one client at a time.

## Start a session

```text
slopstation_cli --exe roms/tests/bin/cpu/cop.exe --debug-server 12345 --debug-wait
```

Output:

```text
debug: listening on 127.0.0.1:12345
debug: waiting for a client
```

Use `--debug-server 0` to pick an ephemeral port; the actual port is printed.
Without `--debug-wait` the machine runs until a client connects; connecting
halts it before the next instruction. `--break-at-entry` stops at the loaded
PS-EXE entry. A disc boot instead stops at the first instruction executed in
main RAM after the BIOS shell hands over.

The CLI is headless. For a windowed run, start `slopstation` with the same debug
options; the debug loop runs on the emulation worker, so the window still pumps
events while the target is halted.

## Attach

```text
$env:Path = "C:\Users\Elias\AppData\Roaming\uv\python\cpython-3.15-windows-x86_64-none;$env:Path"
lldb --no-lldbinit
(lldb) gdb-remote 127.0.0.1:12345
```

The local Windows LLVM 23 build needs its Python runtime DLL on `PATH`; without
it `lldb.exe` exits during startup. That is an installation quirk, not an
emulator requirement. This LLVM build has no MIPS disassembler or MIPS ABI, so
`disassemble` and source-level unwinding are unavailable. Registers, memory,
breakpoints, stepping, and monitor commands work.

The target reports `mipsel`, 32-bit, little-endian, with one CPU thread.

## Registers

```text
(lldb) register read
(lldb) register read r4
(lldb) register write r4 0x12345678
(lldb) register read r4
(lldb) register write pc 0x80011bf8
(lldb) stepi
(lldb) register read pc
```

The register set is:

- `r0`..`r31`, `lo`, `hi`, `pc`.
- `sr`, `badvaddr`, `cause`, `epc`, `prid`.
- `gte_data0`..`gte_data31` and `gte_ctrl0`..`gte_ctrl31`.

`r0` writes are ignored. A PC write starts a fresh fetch and clears delay-slot
and pending-load state. Writing `sr` refreshes the interrupt line.

## Memory

```text
(lldb) memory read -s4 -fx -c8 0x80011bf8
(lldb) memory write -s4 0x00100000 0x11223344
(lldb) memory read -s4 -fx -c1 0x00100000
(lldb) memory read -s4 -fx -c1 0xBFC00000
(lldb) memory read -s4 -fx -c1 0x1F801814
```

Guest RAM, its mirrors, BIOS, scratchpad, and memory-mapped I/O use the normal
bus. Unmapped addresses return an error.

VRAM, SPU RAM, memory-card data, and the MDEC buffers live at the debug-only
addresses in [debug-state.md](debug-state.md). State blocks are read-only;
VRAM and SPU RAM accept writes through the memory path:

```text
(lldb) memory write -s2 0xF0000000 0x1234
(lldb) memory read -s2 -fx -c1 0xF0000000
(lldb) memory write -s4 0xE0030000 0x1     # rejected: state block
```

## Breakpoints and stepping

```text
(lldb) breakpoint set --address 0x80011c18
(lldb) continue
(lldb) register read pc
(lldb) stepi
(lldb) breakpoint delete 1
```

A breakpoint stops before the instruction executes; `continue` skips the
breakpoint it was stopped on and stops there again only after control returns.
`stepi` executes exactly one guest instruction. A client disconnect halts the
machine; an explicit `detach` resumes it unless it was started with
`--debug-wait`.

## Monitor commands

`process plugin packet monitor` sends a `qRcmd` command. The text appears as
console output, followed by `response: OK`.

```text
(lldb) process plugin packet monitor "fields gpu.status"
(lldb) process plugin packet monitor "fields spu.voice[3]"
(lldb) process plugin packet monitor "fields timers.channel[0].mode"
(lldb) process plugin packet monitor "fields gpu --depth 1"
(lldb) process plugin packet monitor "fields spu.voice --depth 2 --limit 2"
(lldb) process plugin packet monitor "fields gpu --category guest"
(lldb) process plugin packet monitor "disas"
(lldb) process plugin packet monitor "disas 0x80011bf8 8"
(lldb) process plugin packet monitor "gpu"
(lldb) process plugin packet monitor "timers"
(lldb) process plugin packet monitor "dma"
(lldb) process plugin packet monitor "irq"
(lldb) process plugin packet monitor "spu"
(lldb) process plugin packet monitor "cdrom"
(lldb) process plugin packet monitor "mdec"
(lldb) process plugin packet monitor "sio0"
(lldb) process plugin packet monitor "disc"
(lldb) process plugin packet monitor "gte"
(lldb) process plugin packet monitor "bus"
(lldb) process plugin packet monitor "cache"
(lldb) process plugin packet monitor "machine"
```

`<subsystem>` prints its top-level fields, excluding host pointers and padding.
`fields <path>` prints paths, offsets, sizes, raw values, and decoded status
bits. Paths and the full region map are documented in
[debug-state.md](debug-state.md).

`disas` reads guest memory and prints the address, word, and instruction text.
It defaults to the current PC and accepts `disas ADDR COUNT` (at most 64
instructions). LLDB's own MIPS disassembler is not required.

Agents that want the same state as versioned JSON instead of console text can
use the `slopstation_dbg` client; see [agent-debugging.md](agent-debugging.md).

Every monitor query reads plain state. It never consumes a CD/SPU FIFO, clears
a flag, or advances a timer.

## Example session

```text
slopstation_cli --exe roms/tests/bin/cpu/cop.exe --debug-server 12345 --debug-wait
lldb --no-lldbinit
(lldb) gdb-remote 127.0.0.1:12345
(lldb) register read pc
(lldb) memory read -s4 -fx -c8 0x80011bf8
(lldb) breakpoint set --address 0x80011c18
(lldb) continue
(lldb) register read r4
(lldb) stepi
(lldb) process plugin packet monitor "fields gpu.status"
(lldb) process plugin packet monitor "gpu"
(lldb) detach
(lldb) quit
```

The first attach stops at the PS-EXE entry (`0x80011bf8` for the CPU test ROM).
The breakpoint at `0x80011c18` stops before that instruction; `stepi` advances
to `0x80011c1c`. Detach resumes the emulator.

## Without the flag

A run without `--debug-server` opens no socket and keeps the normal scheduled
block path. `--debug-server` forces the precise one-instruction path for the
session, and the server never calls `machine_run`.

Hardware references: `ps1_docs/system/iomap.md`,
`ps1_docs/cpu/cpuspecifications.md`, `ps1_docs/gpu/status-register.md`,
`ps1_docs/system/timers.md`, `ps1_docs/spu/soundprocessingunitspu.md`,
`ps1_docs/cdr/`, and `ps1_docs/sio/`.
