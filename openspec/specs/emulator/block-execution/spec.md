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
machine reset, or a host-side program load SHALL invalidate cached blocks.
Writes to RAM alone SHALL NOT invalidate, matching the hardware contract that
software flushes after modifying code. ps1_docs/kernelbios/file-execute-and-flush-cache.md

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
