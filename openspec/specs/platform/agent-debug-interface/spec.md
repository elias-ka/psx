# platform/agent-debug-interface Specification

## Purpose

Gives LLM agents and scripts a deterministic, machine-readable way to inspect
and control SlopStation through bounded runs, JSON responses, decoded device state, and
explicit errors, without driving an interactive debugger.

## Requirements

### Requirement: The agent interface is opt-in and local by default

The emulator SHALL NOT expose the agent debug endpoint unless the corresponding
option is supplied. When enabled, it SHALL listen on the requested address and
port, default to `127.0.0.1`, and serve one agent client at a time.

#### Scenario: A normal run exposes no agent endpoint

- **WHEN** slopstation runs without the agent debug option
- **THEN** no agent debug port is opened

#### Scenario: The agent client connects

- **WHEN** slopstation runs with the agent debug endpoint enabled
- **THEN** `slopstation_dbg` can connect and issue commands

#### Scenario: A second agent client is refused

- **WHEN** one agent client is attached and another connects
- **THEN** the second connection is closed and the first session continues

### Requirement: Requests and responses are line-oriented versioned JSON

The client and server SHALL exchange one request per line and one JSON object
per response. Every response SHALL include a protocol version and a success
flag. Failures SHALL include a stable error code, a message, and a recovery
hint where one exists.

#### Scenario: A successful command returns JSON

- **WHEN** an agent sends a valid `state` request
- **THEN** the response is a single JSON object with `ok: true` and the protocol version

#### Scenario: A failed command returns a structured error

- **WHEN** an agent requests a read while the machine is running
- **THEN** the response is a JSON object with `ok: false`, an error code, and a hint to halt first

#### Scenario: Diagnostics do not corrupt JSON output

- **WHEN** the emulator emits a warning while the agent is using `--json`
- **THEN** the warning goes to stderr and stdout remains one JSON object per response

### Requirement: Commands are discoverable

The agent client SHALL provide machine-readable help and a schema command that
list available commands, their arguments, and examples. Command names and
argument forms SHALL remain stable within a protocol version.

#### Scenario: Help returns commands as data

- **WHEN** an agent requests `help --json`
- **THEN** the response lists every supported command with its arguments and an example

#### Scenario: Schema describes response shapes

- **WHEN** an agent requests `schema`
- **THEN** the response describes the success, error, state, register, and stop-reason shapes

### Requirement: Runs are bounded and always return a stop reason

Run, run-to, and step commands SHALL accept a cycle limit, a frame limit, or a
host timeout and SHALL return after a stop condition. The stop reason SHALL be
one of `breakpoint`, `step`, `cycle_limit`, `frame_limit`, `timeout`,
`interrupt`, `detached`, or `error`.

#### Scenario: A cycle limit stops the run

- **WHEN** an agent runs with a cycle limit that is reached before any breakpoint
- **THEN** the response reports `cycle_limit`, the number of cycles run, and the current PC

#### Scenario: A frame limit stops the run

- **WHEN** an agent runs with a frame limit and the emulated display completes that many fields
- **THEN** the response reports `frame_limit` and the completed frame count

#### Scenario: Run-to stops at an address

- **WHEN** an agent requests run-to an address that the guest reaches within the cycle limit
- **THEN** the response reports `breakpoint` and the target address

#### Scenario: A timeout cannot hang the agent

- **WHEN** an agent runs with a host timeout and the guest does not stop first
- **THEN** the response reports `timeout`, the machine is halted, and the PC is available

### Requirement: State and register views are compact and named

The `state` command SHALL return a compact summary of the halt reason, PC,
cycles, frame, scanline, GPU status, and interrupt state, and SHALL accept a
subsystem filter for a deeper view. The `regs` command SHALL return registers
keyed by both numeric and ABI names where applicable.

#### Scenario: State fits in one compact response

- **WHEN** an agent requests `state`
- **THEN** the response contains the halt reason, PC, cycles, frame, scanline, GPU status, and interrupt state

#### Scenario: A subsystem can be inspected in depth

- **WHEN** an agent requests `state --subsystem spu`
- **THEN** the response includes the SPU fields exposed by the shared state schema

#### Scenario: Registers use ABI names

- **WHEN** an agent requests `regs --abi`
- **THEN** the response includes names such as `sp`, `ra`, `a0`, and `v0` alongside the raw register numbers

#### Scenario: The full register dump is opt-in

- **WHEN** an agent requests `regs` without the full option
- **THEN** the response omits GTE registers that were not asked for

### Requirement: Memory reads and writes are explicit and bounded

Reads SHALL be capped at a documented maximum response size and SHALL be
rejectable with an unmapped-address error. Writes SHALL require an explicit
write command. Reads of side-effecting I/O SHALL carry a warning. Large regions
SHALL be written to a file instead of returned inline.

#### Scenario: A bounded read succeeds

- **WHEN** an agent reads a small range of main RAM while halted
- **THEN** the response contains the requested bytes and the address range

#### Scenario: An oversized read is rejected

- **WHEN** an agent requests more bytes than the documented maximum
- **THEN** the response is an error that states the limit and suggests a file output

#### Scenario: An I/O read warns about side effects

- **WHEN** an agent reads an I/O address whose bus read changes device state
- **THEN** the response includes a side-effect warning

#### Scenario: A write is visible to the next instruction

- **WHEN** an agent writes memory and then steps
- **THEN** the next instruction observes the written value

### Requirement: Every subsystem field is queryable

The client SHALL provide a `fields` command over the shared debug state schema.
It SHALL accept a subsystem, a field path, a depth, a category filter, and an
array limit, and SHALL return each field's path, offset, type, size, category,
raw value, and decoded value where available. State blocks SHALL be read-only.

#### Scenario: A leaf field is queried

- **WHEN** an agent requests `fields spu.voice[3].pitch_reg`
- **THEN** the response includes the path, offset, type, size, and current value

#### Scenario: A subsystem is listed shallowly

- **WHEN** an agent requests `fields gpu --depth 1`
- **THEN** the response lists the top-level GPU fields without expanding every nested value

#### Scenario: A category filter is applied

- **WHEN** an agent requests fields with the `guest` category
- **THEN** scheduler cursors and other emulator-internal fields are omitted

#### Scenario: A raw state block write is rejected

- **WHEN** an agent writes to a subsystem state block
- **THEN** the response is an error and the state is unchanged

#### Scenario: An excluded pointer is explained

- **WHEN** an agent lists excluded fields
- **THEN** each entry includes a reason such as host pointer or file mapping

### Requirement: Device summaries cover every subsystem

The client SHALL provide summaries for machine, bus, cache, CPU, GPU, timers,
DMA, interrupts, SPU, CD-ROM, MDEC, SIO0/pad, memory card, disc, and GTE. The
summaries SHALL be decoded, read-only, and consistent with the field schema.

#### Scenario: The GPU summary is decoded

- **WHEN** an agent requests `gpu`
- **THEN** the response names the display area, draw area, texture page, mask state, DMA direction, field, and scanline

#### Scenario: Timer modes are decoded

- **WHEN** an agent requests `timers`
- **THEN** each channel reports its counter, target, mode bits, and interrupt state with named fields

#### Scenario: Audio and controller state are available

- **WHEN** an agent requests `spu` or `sio0`
- **THEN** the response includes decoded voice, envelope, transfer, pad, and memory-card protocol fields

#### Scenario: Summaries are read-only

- **WHEN** an agent requests a device summary twice with no run between requests
- **THEN** the emulated device state is unchanged

### Requirement: Snapshots and diffs are available

The client SHALL capture named snapshots of selected subsystems and diff two
snapshots. A snapshot SHALL include schema and build tags; a diff SHALL report
changed field paths with before and after values and SHALL omit unchanged
fields.

#### Scenario: A subsystem snapshot is complete

- **WHEN** an agent snapshots the SPU
- **THEN** the snapshot contains every exposed SPU field, including all voices

#### Scenario: A step produces a small diff

- **WHEN** an agent snapshots, steps one instruction, and snapshots again
- **THEN** the diff reports the changed CPU, cycle, and device fields and omits unchanged fields

#### Scenario: Mismatched snapshots are rejected

- **WHEN** an agent diffs snapshots from different schema or build tags
- **THEN** the response is an error rather than a misleading diff

### Requirement: Breakpoints have stable identities and hit counts

The client SHALL support adding, removing, and listing breakpoints. Each
breakpoint SHALL have an identifier, an address, an enabled state, and a hit
count. A stop caused by a breakpoint SHALL report that identifier.

#### Scenario: A breakpoint is listed after creation

- **WHEN** an agent adds a breakpoint at an address and lists breakpoints
- **THEN** the list contains the new breakpoint with a stable identifier and a zero hit count

#### Scenario: A hit increments the count

- **WHEN** the guest stops at a breakpoint
- **THEN** the response reports the breakpoint identifier and its hit count is incremented

#### Scenario: A breakpoint can be removed by identifier

- **WHEN** an agent removes a breakpoint by identifier and continues
- **THEN** the machine no longer stops at that address

### Requirement: Disassembly is available without LLDB MIPS support

The client SHALL provide a disassembly command that reads guest memory and
returns the address, raw word, and instruction text for a bounded number of
instructions. It SHALL work when the host LLDB build has no MIPS disassembler.

#### Scenario: Disassembly starts at the PC

- **WHEN** an agent requests disassembly at the current PC
- **THEN** the response contains instruction text for the requested count starting at that address

#### Scenario: The count is bounded

- **WHEN** an agent requests more instructions than the documented maximum
- **THEN** the response is an error that states the limit

### Requirement: Visual state is available as files

The client SHALL provide a screenshot command that writes the current displayed
frame as a PNG file and a VRAM command that can report a hash, a bounded
rectangle, or write a dump file. These commands SHALL return paths or hashes
rather than large pixel arrays.

#### Scenario: A screenshot is written to a path

- **WHEN** an agent requests a screenshot with a file path
- **THEN** the file exists at that path and the response reports the path and dimensions

#### Scenario: VRAM can be compared by hash

- **WHEN** an agent requests the VRAM hash at two different stops
- **THEN** identical VRAM produces the same hash and changed VRAM produces a different hash

### Requirement: Recent execution can be traced

The client SHALL provide a last-PC trace and a filtered device trace. Traces
SHALL be bounded, SHALL be enabled only on request, and SHALL report the number
of entries returned and whether older entries were dropped.

#### Scenario: The last PCs are returned

- **WHEN** an agent requests the last 64 PCs after a stalled run
- **THEN** the response contains up to 64 addresses in execution order and the newest PC

#### Scenario: A device trace can be filtered

- **WHEN** an agent requests a trace filtered to GPU accesses
- **THEN** the response contains only GPU access entries within the requested bound

### Requirement: The server announces a ready endpoint

When the agent endpoint is enabled on an ephemeral port, the emulator SHALL
print a machine-readable ready line containing the transport and the actual
port. The line SHALL be emitted after the socket is listening.

#### Scenario: An agent discovers an ephemeral port

- **WHEN** slopstation starts with the agent endpoint on port zero
- **THEN** its output contains a ready line with the actual listening port before it waits for a client

### Requirement: Session state is explicit and safe

The machine SHALL remain halted between agent commands. A command that resumes
execution SHALL return only after a stop condition. If the agent disconnects
while the machine is running, the server SHALL halt at the next instruction.

#### Scenario: The machine stays halted after a command

- **WHEN** an agent reads state twice with no run between the requests
- **THEN** the PC and cycle count are unchanged

#### Scenario: A dropped agent connection stops the guest

- **WHEN** the agent client disconnects during a bounded run
- **THEN** the machine halts before the next instruction

### Requirement: Agent and LLDB views agree

For the same halted machine state, the agent interface and the debug server
SHALL report the same register values, memory bytes, breakpoint addresses, and
field-schema values for every exposed subsystem.

#### Scenario: Registers match across front-ends

- **WHEN** the same halted machine is inspected through LLDB and through the agent interface
- **THEN** both report identical PC and general-purpose register values

#### Scenario: Device state matches across front-ends

- **WHEN** the same halted machine is inspected through LLDB and through the agent interface
- **THEN** both report identical GPUSTAT, timer counter, and interrupt values

#### Scenario: Field values match across front-ends

- **WHEN** the same halted machine is queried through `monitor fields` and through the agent field command
- **THEN** both report the same offsets, values, and decoded names for paths such as `spu.voice[3].env_level` and `cdrom.position_lba`
