# platform/debug-server Specification

## Purpose

Lets a GDB Remote Serial Protocol client such as LLDB inspect and control a
running SlopStation machine, including CPU registers, guest memory, breakpoints, and
decoded device state, without changing emulated behavior.

## Requirements

### Requirement: The debug server is opt-in and local by default

The emulator SHALL NOT open a debug socket unless a debug-server option is
supplied. When enabled, it SHALL listen on the requested TCP address and port,
defaulting to `127.0.0.1`, and SHALL serve at most one client at a time.

#### Scenario: A normal run opens no debug socket

- **WHEN** slopstation runs without a debug-server option
- **THEN** no debug TCP port is opened

#### Scenario: An enabled server accepts a client

- **WHEN** slopstation runs with the debug server enabled on a port
- **THEN** an LLDB or GDB client can connect to that port

#### Scenario: A second client does not disturb the first

- **WHEN** one client is already attached and another connection arrives
- **THEN** the second connection is closed and the first session continues

### Requirement: The server speaks the GDB Remote Serial Protocol

The server SHALL frame packets as `$payload#checksum`, acknowledge requests,
support no-ack mode, and accept the interrupt byte. Unsupported packets SHALL
receive an empty response without closing the connection.

#### Scenario: A checksummed request is answered

- **WHEN** a client sends a valid `g` packet
- **THEN** the server replies with a checksummed packet containing the register values

#### Scenario: No-ack mode is entered

- **WHEN** a client requests no-ack mode
- **THEN** the server stops requiring acknowledgements for subsequent packets

#### Scenario: An unknown packet is harmless

- **WHEN** a client sends a packet the server does not implement
- **THEN** the server replies with an empty response and the session stays alive

### Requirement: The target identifies as a 32-bit little-endian MIPS CPU

The server SHALL report one CPU thread and a 32-bit little-endian MIPS target
with 4-byte pointers. Host and process information SHALL agree on the
architecture, byte order, and pointer size.

#### Scenario: LLDB learns the target identity

- **WHEN** a client requests host and process information
- **THEN** the replies identify a `mipsel` 32-bit little-endian target with one thread

#### Scenario: The thread list has one entry

- **WHEN** a client requests the thread list
- **THEN** the server reports exactly one thread

### Requirement: Connecting halts the machine

On client connection, the server SHALL halt the machine before the next
instruction and report a stopped state. Without the wait option, the machine
SHALL run normally until the connection is accepted.

#### Scenario: Attaching stops before the next instruction

- **WHEN** a client connects while the machine is running
- **THEN** the machine stops before executing the next guest instruction and reports where it stopped

#### Scenario: Connecting to a halted machine reports its PC

- **WHEN** a client connects while the machine is already halted
- **THEN** the server reports the current program counter without executing an instruction

### Requirement: The server exposes CPU and GTE registers

The server SHALL expose the 32 general-purpose registers, HI, LO, PC, the CP0
registers `SR`, `CAUSE`, `EPC`, `BADVADDR`, and `PRID`, and the GTE data and
control registers. The advertised target description SHALL match the register
layout used by register read packets.

#### Scenario: LLDB reads the CPU registers

- **WHEN** a client reads all registers while halted
- **THEN** the reply contains the values of every advertised CPU and GTE register

#### Scenario: The target description names the registers

- **WHEN** a client requests the target description
- **THEN** it receives names for the general-purpose, CP0, and GTE registers that match the register packet layout

### Requirement: Register writes take effect at the next instruction

Writes to writable registers SHALL be visible to the next executed instruction.
A write to register zero SHALL be ignored. A write to the program counter SHALL
start a fresh fetch at the new address.

#### Scenario: A written general-purpose register is observed

- **WHEN** a client writes a general-purpose register and single-steps
- **THEN** the instruction reads the written value

#### Scenario: Register zero cannot be changed

- **WHEN** a client writes a nonzero value to register zero
- **THEN** subsequent reads still report zero

#### Scenario: A written PC changes the next fetch

- **WHEN** a client writes the program counter and then reads it
- **THEN** the reported PC is the newly written address

### Requirement: The server exposes guest memory

The server SHALL support byte-granular reads and writes to main RAM and its
mirrors, BIOS, scratchpad, and the memory-mapped I/O region. Reads and writes of
I/O SHALL use the emulated bus semantics. Unmapped addresses SHALL return an
error rather than fabricated data.

#### Scenario: Main RAM is read and written

- **WHEN** a client reads a RAM address and writes a new value to it
- **THEN** a subsequent read returns the written value

#### Scenario: BIOS contents are readable

- **WHEN** a client reads an address in the BIOS region
- **THEN** the reply contains the corresponding BIOS bytes

#### Scenario: An unmapped address is rejected

- **WHEN** a client reads an address that the machine does not map
- **THEN** the server returns an error and no data

### Requirement: The server exposes the shared debug state map

The server SHALL expose the read-only subsystem state blocks and the VRAM, SPU
RAM, memory-card, and MDEC buffer regions from `platform/debug-state` at their
documented addresses. State-block writes SHALL be rejected; VRAM and SPU RAM
writes SHALL operate on the live storage the emulator uses.

#### Scenario: Reading a state block returns live fields

- **WHEN** a client reads the GPU state block while halted
- **THEN** the bytes match the GPU's current draw, display, and scanline state

#### Scenario: State blocks are read-only

- **WHEN** a client writes to a subsystem state block
- **THEN** the write is rejected and the state is unchanged

#### Scenario: Writing VRAM affects the next frame

- **WHEN** a client writes pixels through the VRAM debug region and resumes
- **THEN** the next displayed frame reflects the written pixels

#### Scenario: Reading SPU RAM returns the sample storage

- **WHEN** a client reads the SPU RAM debug region
- **THEN** the bytes correspond to the SPU's current sample RAM

### Requirement: Execution can continue, step, and halt

Continue SHALL run the guest until a breakpoint, an interrupt, or a detach.
Single-step SHALL execute exactly one guest instruction. An interrupt SHALL halt
the machine before the next instruction.

#### Scenario: A single step advances one instruction

- **WHEN** a client single-steps while halted
- **THEN** exactly one guest instruction executes and the server reports the new PC

#### Scenario: Continue stops at a breakpoint

- **WHEN** a client continues and the guest reaches a breakpoint address
- **THEN** the machine stops before executing that instruction

#### Scenario: Interrupt stops a running machine

- **WHEN** a client sends an interrupt while the machine is running
- **THEN** the machine stops before the next instruction and reports a stopped state

### Requirement: PC breakpoints stop before the instruction

Setting a breakpoint at a guest address SHALL cause the machine to stop before
executing the instruction at that address. Clearing it SHALL take effect on the
next continue. A breakpoint SHALL remain active across multiple continues until
it is cleared.

#### Scenario: A breakpoint is hit more than once

- **WHEN** the guest reaches the same breakpoint on two separate continues
- **THEN** the machine stops before the instruction both times

#### Scenario: A cleared breakpoint no longer stops

- **WHEN** a client clears a breakpoint and continues
- **THEN** the machine does not stop at that address

### Requirement: The client can start halted or stop at program entry

With the wait option, the server SHALL halt before the first instruction until
a client connects. With the entry option, the server SHALL stop at the loaded
PS-EXE or disc boot entry after sideload.

#### Scenario: Wait mode starts at power-on

- **WHEN** slopstation starts with the wait option and no client has connected
- **THEN** no guest instruction has executed

#### Scenario: Entry mode stops at the loaded program

- **WHEN** a PS-EXE or disc boot executable is loaded and the entry option is enabled
- **THEN** the machine stops at the executable's entry address before its first instruction

### Requirement: Monitor commands expose fields and decoded state

The server SHALL provide `monitor fields` over the shared field schema, with
path, depth, and category filters, and curated summaries for every exposed
subsystem: machine, bus, cache, CPU, GPU, timers, DMA, interrupts, SPU, CD-ROM,
MDEC, SIO0/pad, memory card, disc, and GTE. Monitor commands SHALL NOT change
emulated state.

#### Scenario: A field path is queried

- **WHEN** a client requests `monitor fields spu.voice[3].pitch_reg` while halted
- **THEN** the reply includes the path, offset, type, size, and current value

#### Scenario: The GPU summary reports display and draw state

- **WHEN** a client requests the GPU monitor command while halted
- **THEN** the reply includes GPUSTAT, display enable and area, draw area, texture page, and mask state

#### Scenario: A category filter is applied

- **WHEN** a client requests fields with the `guest` category
- **THEN** scheduler cursors and other emulator-internal fields are omitted

#### Scenario: A summary does not perturb timers

- **WHEN** a client requests the timer summary
- **THEN** the timer counters and flags are unchanged by the request

#### Scenario: An unknown monitor command is reported

- **WHEN** a client requests a monitor command the server does not implement
- **THEN** the server returns an error and keeps the session alive

### Requirement: Debug execution preserves precise device timing

While a debug client is attached, execution SHALL advance the CPU and devices
with the same per-instruction timing as the precise machine step. The server
SHALL NOT switch that session to the scheduled block path.

#### Scenario: Stepping advances devices once per instruction

- **WHEN** a client steps the machine by N instructions
- **THEN** the GPU, timers, SIO0, CD-ROM, DMA, and SPU have advanced by exactly the cycles of those N instructions

### Requirement: Client loss halts an unattended machine

If the client connection ends while the machine is running, the server SHALL
halt at the next instruction. An explicit detach SHALL leave the machine running
unless the session was started in wait mode.

#### Scenario: A dropped connection stops the guest

- **WHEN** the client disconnects during a continue
- **THEN** the machine stops before the next instruction instead of running unattended

#### Scenario: Detach resumes a normal run

- **WHEN** a client explicitly detaches from a machine that was running
- **THEN** the machine continues running

### Requirement: An idle debug listener does not slow emulation

A run that opens a debug listener with no client attached SHALL execute the same
frames at the same speed as a run without a listener. The per-instruction
precise path and the per-step debug hooks SHALL engage only while a client is
attached.

Attaching SHALL halt the machine before its next step, and detaching SHALL
return the run to its unattached speed without resetting the machine.

#### Scenario: Booting with a listener open matches a plain run

- **WHEN** a disc boots with `--debug-json` open and no client connects
- **THEN** the fields per second match the same boot without the option, and the frame buffer and pixel-tag dumps are byte-identical

#### Scenario: Attaching halts before the next step

- **WHEN** a client connects to a running machine
- **THEN** the machine halts and the client can read registers, step, and resume

#### Scenario: Detaching restores speed

- **WHEN** the last client detaches or its connection drops
- **THEN** the scheduled block path resumes and the field rate returns to the unattached value

#### Scenario: `--precise` is unaffected

- **WHEN** a run is started with `--precise`
- **THEN** it still single-steps from the first instruction, with or without a listener
