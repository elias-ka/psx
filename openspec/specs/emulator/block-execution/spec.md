# emulator/block-execution Specification

## Purpose

Executes straight-line instruction blocks decoded from main RAM so repeated code
runs without re-decoding every instruction, while preserving the architectural
effects of one-instruction-at-a-time execution.

## Requirements

### Requirement: Cached blocks preserve architectural state

Executing a cached block SHALL produce the same architectural state and consume
the same cycles as executing its instructions one at a time, including delay
slots, pending loads, exceptions, multiply and divide stalls, and GTE command
latency.

#### Scenario: Straight-line block

- **WHEN** a block of independent integer instructions is executed
- **THEN** the general registers, HI/LO, program counters, and consumed cycles match single-step execution

#### Scenario: Block ends in a branch and delay slot

- **WHEN** a block ends with a branch or jump and its delay slot
- **THEN** the delay slot executes before control transfers and a taken branch also sets the branch-delay exception bit when an exception follows

#### Scenario: Load result waits for its delay slot

- **WHEN** a block contains a load whose immediately following instruction reads the loaded register
- **THEN** the following instruction observes the register value from before the load

#### Scenario: Exception abandons the block

- **WHEN** an instruction in a block takes an exception
- **THEN** the block stops, EPC and BADVADDR match the faulting instruction, and execution resumes at the exception vector

#### Scenario: Multiply and divide latency

- **WHEN** a block executes a multiply or divide followed by a result read
- **THEN** the reported cycles include the same stall as single-step execution

### Requirement: Cached blocks are built only from main RAM

The cache SHALL hold only blocks fetched from main RAM. Fetches from BIOS ROM,
the scratchpad, or I/O SHALL use the one-instruction path, and a fetch fault
SHALL still raise the documented exception. RAM mirror addresses SHALL be
cacheable and SHALL charge the fetch cost of the address actually used.

#### Scenario: BIOS fetch uses the single-step path

- **WHEN** the CPU fetches an instruction from BIOS ROM
- **THEN** that instruction executes without entering a cached RAM block

#### Scenario: Scratchpad and I/O fetches are not cached

- **WHEN** the CPU fetches from the scratchpad or from I/O space
- **THEN** the fetch follows the existing single-step rules, including any fetch fault

#### Scenario: RAM mirror fetch cost

- **WHEN** the same RAM code executes through KUSEG, KSEG0, and KSEG1 addresses
- **THEN** each path charges that address's documented fetch cost

### Requirement: Cache invalidation follows the guest flush contract

A write to the cache-control register at `FFFE0130h`, a bus mapping change, a
machine reset, or a host-side program load SHALL invalidate cached blocks,
except that a cache-control flush MAY revalidate a block in place when its
instruction words and bus mapping are unchanged. Writes to RAM alone SHALL NOT
invalidate, matching the hardware contract that software flushes after modifying
code. ps1_docs/kernelbios/file-execute-and-flush-cache.md

#### Scenario: Flush after writing code

- **WHEN** software writes new instructions to RAM and then writes the cache-control register
- **THEN** subsequent fetches execute the new instructions

#### Scenario: Write without a flush

- **WHEN** software writes to RAM without writing the cache-control register
- **THEN** already-cached code may continue to execute, as on hardware

#### Scenario: Reset and host load invalidate the cache

- **WHEN** the machine is reset or the host copies a PS-EXE into RAM
- **THEN** no previously cached block is reused for the changed memory

#### Scenario: Flush inside a block

- **WHEN** an instruction inside a block writes the cache-control register
- **THEN** the block stops after that instruction and the next instruction is fetched from the new code

#### Scenario: Flush with unchanged words

- **WHEN** software writes the cache-control register without changing the block's instructions
- **THEN** the block may be reused and subsequent fetches execute the same instructions

### Requirement: Observation PCs are never executed inside a block

A cached block SHALL NOT contain an instruction at a registered observation PC.
A scheduled run SHALL stop before executing that instruction so the observer can
act.

#### Scenario: Sideload hook

- **WHEN** the next instruction is the PS-EXE sideload hook
- **THEN** the scheduled run stops before executing it and reports the stop to the caller

#### Scenario: BIOS TTY call site

- **WHEN** the next instruction is a registered BIOS TTY call site
- **THEN** the scheduled run stops before executing it so the TTY poller sees it

### Requirement: Blocks terminate at architecture-visible boundaries

A block SHALL end at a control transfer and its delay slot, at an I/O or
cache-flush store, at an instruction that takes an exception, and at a configured
maximum length. A block SHALL NOT continue executing after an exception or a
flush.

#### Scenario: I/O store ends the block

- **WHEN** an instruction stores to a device register
- **THEN** the block ends after that store so the machine can service the device effect immediately

#### Scenario: Exception ends the block

- **WHEN** a load, store, syscall, break, overflow, or coprocessor-unusable exception occurs
- **THEN** no later instruction in that block executes

#### Scenario: Maximum block length

- **WHEN** a straight-line sequence reaches the configured maximum block length
- **THEN** the block ends and the next instruction begins a new block

### Requirement: Load-delay specialization preserves load-delay semantics

When a load's delay slot does not read the destination register, the load result
MAY commit immediately. When the delay slot writes the destination register, the
earlier load SHALL be discarded. `LWL` and `LWR` SHALL merge against the value
the destination had before the load, including a pending load. ps1_docs/cpu/cpuspecifications.md

#### Scenario: Delay slot ignores the loaded register

- **WHEN** the instruction after a load reads a different register
- **THEN** the loaded value is visible immediately with no pending-load state

#### Scenario: Delay slot writes the loaded register

- **WHEN** the instruction after a load writes the load's destination
- **THEN** the earlier load never reaches the destination

#### Scenario: LWL and LWR merge base

- **WHEN** an LWL or LWR follows a load to the same register
- **THEN** the merge uses the pending value exactly as single-step execution does

### Requirement: Fastmem accesses match checked accesses

An access performed through the guest window SHALL return or store the same value
and consume the same cycles as the checked bus path, including RAM mirrors, BIOS
reads, alignment faults, and load-delay behavior.

#### Scenario: RAM load and store

- **WHEN** a generated RAM load or store runs through the window
- **THEN** the value or memory effect and the consumed cycles match the checked path

#### Scenario: RAM mirror alias

- **WHEN** the same physical RAM byte is accessed through a mirror alias
- **THEN** the window and the checked path observe the same value

#### Scenario: BIOS read

- **WHEN** a generated read targets BIOS ROM
- **THEN** the value matches the checked path and the consumed cycles include the documented ROM cost

#### Scenario: Misaligned access

- **WHEN** a generated access is misaligned for its width
- **THEN** it faults and raises the documented address exception rather than performing a host access

### Requirement: A fastmem fault preserves the guest access

A window fault on a generated access SHALL patch that callsite to a checked slow
path, resume the same guest instruction, and complete exactly one access. The
fault SHALL NOT skip, duplicate, or partially apply the instruction.

#### Scenario: First I/O access

- **WHEN** a generated access first targets an I/O register
- **THEN** it faults once, the callsite is patched, subsequent executions use the checked path, and the value and cycles match the interpreter

#### Scenario: Unmapped or KSEG2 access

- **WHEN** a generated access targets an unmapped address or KSEG2
- **THEN** the checked path raises the documented bus error and the host does not terminate

#### Scenario: BIOS write

- **WHEN** a generated store targets BIOS
- **THEN** the checked path discards the write without modifying BIOS

#### Scenario: Single application

- **WHEN** a faulting store is resumed through the slow path
- **THEN** the store is applied exactly once and no earlier partial effect remains

### Requirement: Fastmem patch state follows mapping generations

A pure guest flush MAY keep compiled code and patched callsites when the block
words and mapping are unchanged. A mapping change SHALL discard both.

#### Scenario: Pure flush with unchanged code

- **WHEN** software flushes the cache without changing instructions or mappings
- **THEN** compiled code may be reused and already-patched callsites do not fault again

#### Scenario: Mapping change

- **WHEN** the RAM or BIOS mirror mapping changes
- **THEN** compiled code built under the old mapping is discarded and patch marks are cleared

### Requirement: Fastmem falls back when unavailable

When the window is disabled or unavailable, the JIT SHALL use the checked fast
path and all suites SHALL pass.

#### Scenario: Fastmem disabled

- **WHEN** fastmem is disabled at run time
- **THEN** the JIT uses the checked fast path and guest state and cycles are unchanged

#### Scenario: No window

- **WHEN** the host cannot provide the window
- **THEN** the JIT uses the checked fast path

#### Scenario: JIT disabled

- **WHEN** the JIT is disabled
- **THEN** the window is not required for correct execution

#### Scenario: Paranoid verification

- **WHEN** the block cache's paranoid verification is enabled
- **THEN** fastmem patching is bypassed so the verification sees checked accesses

### Requirement: Fastmem preserves device and observation boundaries

Fastmem SHALL NOT change block termination: a device-register store still sets
the immediate boundary and ends the block, a cache-flush store still ends the
block, and observation PCs, interrupt checks, and deadline checks are unchanged.

#### Scenario: Device-register store

- **WHEN** a generated store targets a device register
- **THEN** the device effect is applied, the block exits after the store, and the machine services the effect before the next block

#### Scenario: Cache-flush store

- **WHEN** a generated store targets the cache-control register
- **THEN** the block exits and the next instruction is fetched from the new code

#### Scenario: RAM store

- **WHEN** a generated store targets RAM
- **THEN** the block continues and no device boundary is raised

#### Scenario: Observation and interrupt checks

- **WHEN** a JIT block starts at an observation PC or with a pending interrupt
- **THEN** the existing stop and exception behavior is preserved
