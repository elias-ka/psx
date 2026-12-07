# emulator/cpu Specification

## Purpose

Executes R3000A MIPS I instructions against the memory bus with branch and load delay, COP0 exceptions, and cache isolation sufficient for CPU test ROMs.

## Requirements

### Requirement: Architectural state and reset
The CPU SHALL expose 32 general-purpose registers, HI/LO, the program counter, and COP0 registers. Reset SHALL set the program counter to the documented BIOS reset vector and initialize general registers to zero.

#### Scenario: Reset state
- **WHEN** the CPU is reset
- **THEN** the program counter is the reset vector, general registers are zero, and HI/LO are zero

#### Scenario: Register zero remains zero
- **WHEN** software writes to general register zero
- **THEN** register zero continues to read as zero

### Requirement: MIPS I instruction execution
The CPU SHALL fetch, decode, and execute the MIPS I integer instruction set, including arithmetic, logic, shifts, multiply/divide, branches, jumps, and loads/stores.

#### Scenario: Arithmetic and logic
- **WHEN** the CPU executes arithmetic and logic instructions
- **THEN** the destination registers contain the documented results

#### Scenario: Multiply and divide
- **WHEN** the CPU executes multiply and divide instructions
- **THEN** HI and LO contain the documented results

### Requirement: Branch delay slots execute
Branch and jump instructions SHALL execute the following instruction as a delay slot before transferring control.

#### Scenario: Taken branch
- **WHEN** a taken branch is followed by a delay-slot instruction
- **THEN** the delay-slot instruction executes before the branch target

#### Scenario: Not-taken branch
- **WHEN** a branch is not taken
- **THEN** its delay-slot instruction still executes before the next sequential instruction

### Requirement: Conditional branch encodings follow PS1 rules

Every `opcode 01h` instruction SHALL behave as a conditional branch: bit 0 of the `rt` field selects the condition, with 0 branching when `rs` is negative and 1 branching when `rs` is non-negative. The link register SHALL be written when `(rt & 1Eh) == 10h`, whether or not the branch is taken, and the branch condition SHALL use `rs`'s value from before the link write.

#### Scenario: Link on a taken branch

- **WHEN** a BLTZAL or BGEZAL branch is taken
- **THEN** the link register receives the return address and execution continues at the branch target

#### Scenario: Link on a branch that is not taken

- **WHEN** a BLTZAL or BGEZAL branch is not taken
- **THEN** the link register still receives the return address and execution continues after the delay slot

#### Scenario: Link register as the condition source

- **WHEN** the branch tests the link register itself
- **THEN** the condition uses the register's value from before the link write

#### Scenario: Undocumented rt field

- **WHEN** an `opcode 01h` instruction uses an `rt` value other than 0, 1, 10h, or 11h
- **THEN** it branches using the condition selected by `rt` bit 0 and links only when bits 1-4 encode 10h

### Requirement: Load results are delayed
A load SHALL make its result available after one subsequent instruction. An instruction that immediately follows a load and reads the loaded register SHALL observe the previous register value.

#### Scenario: Immediate use of a loaded register
- **WHEN** an instruction immediately follows a load and reads the load destination
- **THEN** it observes the destination register's value from before the load

#### Scenario: Use after the delay
- **WHEN** an instruction after the load delay reads the load destination
- **THEN** it observes the loaded value

#### Scenario: A write in the delay slot cancels the pending load
- **WHEN** the instruction immediately after a load writes the same register, including by issuing another load to it
- **THEN** the earlier load's result is discarded and never reaches the register

### Requirement: Loads and stores honor widths
The CPU SHALL support 8-, 16-, and 32-bit loads and stores, plus the unaligned LWL, LWR, SWL, and SWR semantics, through the memory bus.

#### Scenario: Width-specific store and load
- **WHEN** the CPU stores and reloads 8-, 16-, and 32-bit values
- **THEN** the values round-trip at their respective widths

#### Scenario: Unaligned word access
- **WHEN** the CPU executes LWL, LWR, SWL, or SWR
- **THEN** the affected bytes match the documented merge semantics

### Requirement: COP0 exceptions vector correctly
The CPU SHALL take exceptions for interrupts, syscall, break, reserved instruction, coprocessor unusable, address error, overflow, and bus error, updating SR, CAUSE, and EPC and vectoring to the documented handler. For a coprocessor-unusable exception, CAUSE bits 28 through 29 SHALL hold the coprocessor number.

#### Scenario: Syscall exception
- **WHEN** the CPU executes a syscall instruction
- **THEN** CAUSE records the syscall exception and EPC points at the faulting instruction

#### Scenario: Address error
- **WHEN** the CPU performs a misaligned load or store that requires an address error
- **THEN** CAUSE records the address error and EPC points at the faulting instruction

#### Scenario: Overflow
- **WHEN** a signed arithmetic instruction overflows
- **THEN** CAUSE records the overflow exception and EPC points at the faulting instruction

#### Scenario: Coprocessor unusable
- **WHEN** software accesses a disabled coprocessor
- **THEN** CAUSE records the coprocessor-unusable exception with CE set to that coprocessor's number

#### Scenario: Exception entry stacks the SR mode bits
- **WHEN** the CPU takes any exception
- **THEN** SR's current interrupt-enable and mode bits receive the previous pair, the previous pair receives the old pair, and the old pair is cleared

### Requirement: An interrupt taken on a GTE command executes that command

When an interrupt is taken at an instruction that is a COP2 command, the CPU SHALL execute the command before vectoring, and EPC SHALL still point at that command.

#### Scenario: Interrupt pending at a GTE command
- **WHEN** an enabled interrupt is pending when the CPU reaches a COP2 command
- **THEN** the COP2 command executes, its results are visible to the handler, and EPC points at the COP2 command

#### Scenario: Handler skips the command
- **WHEN** the interrupt handler advances EPC past the COP2 command as the BIOS does
- **THEN** the command is not executed a second time

#### Scenario: Interrupt at a non-GTE instruction
- **WHEN** an enabled interrupt is pending at an integer instruction
- **THEN** that instruction does not execute before the handler and EPC points at it

### Requirement: Unimplemented COP0 encodings follow the documented behavior

COP0 registers 16 through 31 SHALL be independent writable scratch storage and SHALL NOT alias GTE state. `BC0F` SHALL branch and `BC0T` SHALL not branch while COP0 is enabled. `lwc0` and `swc0` SHALL raise Coprocessor Unusable only when COP0 is disabled and SHALL be no-ops when it is enabled, matching the conformance ROM.

#### Scenario: Garbage register does not corrupt the GTE
- **WHEN** software writes COP0 register 16 and then reads it back
- **THEN** the value returned is the value written and the GTE registers are unchanged

#### Scenario: BC0F always branches
- **WHEN** the CPU executes `BC0F` with COP0 enabled
- **THEN** control transfers to the branch target after the delay slot

#### Scenario: lwc0 with COP0 disabled
- **WHEN** the CPU executes `lwc0` while COP0 is disabled
- **THEN** CAUSE records Coprocessor Unusable with CE zero

#### Scenario: lwc0 with COP0 enabled
- **WHEN** the CPU executes `lwc0` while COP0 is enabled
- **THEN** no exception is taken and emulation continues

### Requirement: COP0 PRID reports the PS1 processor revision

Reading COP0 register 15 SHALL return the documented PS1 processor revision value `00000002h` rather than zero. ps1_docs/cpu/cpuspecifications.md

#### Scenario: Read the processor revision

- **WHEN** software moves COP0 register 15 to a general-purpose register
- **THEN** the value read is `00000002h`

### Requirement: Interrupts follow COP0 state
The CPU SHALL take an interrupt exception when a pending interrupt is enabled by COP0 status.

#### Scenario: Enabled pending interrupt
- **WHEN** an interrupt is pending and enabled by COP0 status
- **THEN** the CPU takes the interrupt exception before executing the next instruction

#### Scenario: Masked pending interrupt
- **WHEN** an interrupt is pending but disabled by COP0 status
- **THEN** the CPU continues executing without taking the interrupt exception

### Requirement: Cache isolation suppresses stores

When cache isolation is enabled, loads and stores SHALL NOT modify main memory
or the scratchpad and SHALL NOT raise a bus error.

#### Scenario: Store while isolated

- **WHEN** the CPU executes a store while cache isolation is enabled
- **THEN** main memory and the scratchpad are not modified

#### Scenario: Isolated load does not touch memory or fault

- **WHEN** the CPU executes an isolated load from the scratchpad, an I/O
  address, or an unmapped address
- **THEN** the scratchpad and bus are not read and no bus-error exception is
  taken

#### Scenario: Isolation disabled

- **WHEN** cache isolation is disabled and the CPU executes a store
- **THEN** the store reaches the bus and updates its target

### Requirement: CPU steps one instruction at a time

The CPU SHALL expose a step operation that executes one instruction and reports the cycles that instruction consumed.

#### Scenario: Step a single instruction

- **WHEN** the CPU is stepped once
- **THEN** exactly one instruction is executed and the step reports the cycles it consumed

### Requirement: Instructions consume their documented cycles

Every instruction SHALL consume a documented number of CPU cycles. Integer ALU, branch, jump, and coprocessor-move instructions SHALL issue in one cycle, while a load SHALL add the accessed region's cost. A load from the scratchpad SHALL cost 1 cycle, on-die I/O 5, main RAM 7, and BIOS ROM 27 (or 33 when the CD-ROM timing configuration is active). Stores SHALL issue in one cycle through the write queue.

#### Scenario: Integer instruction

- **WHEN** the CPU executes a NOP or an integer ALU instruction
- **THEN** it consumes one cycle

#### Scenario: Main RAM load

- **WHEN** the CPU executes a load from main RAM
- **THEN** it consumes seven cycles

#### Scenario: On-die I/O load

- **WHEN** the CPU executes a load from an on-die register
- **THEN** it consumes five cycles

#### Scenario: Scratchpad and BIOS ROM loads

- **WHEN** the CPU executes a load from the scratchpad or from BIOS ROM
- **THEN** it consumes one cycle or twenty-seven cycles respectively

#### Scenario: Store

- **WHEN** the CPU executes a store to RAM or to a device register
- **THEN** it consumes one cycle

### Requirement: Multiply and divide latency delays result reads

`mult` and `multu` SHALL complete in 6, 9, or 13 cycles according to the magnitude of `rs`, and `div` and `divu` SHALL complete in 36 cycles. A read of HI or LO while an operation is busy SHALL stall the CPU until the result is ready, and a new multiply or divide SHALL replace the pending operation rather than wait for it.

#### Scenario: Fast and slow multiply

- **WHEN** `mult` runs with an `rs` in the fast range or in the slow range
- **THEN** its result becomes ready after 6 or 13 cycles respectively

#### Scenario: Divide

- **WHEN** `div` or `divu` runs
- **THEN** its result becomes ready after 36 cycles

#### Scenario: Result read stalls

- **WHEN** `mflo` or `mfhi` reads a result that is not ready
- **THEN** the CPU stalls until the operation completes

#### Scenario: Replaced operation

- **WHEN** a multiply or divide starts while a previous one is still busy
- **THEN** the new operation replaces it and its own latency applies

### Requirement: GTE commands consume their latency

A GTE command SHALL consume its documented command latency in addition to its one-cycle COP2 issue, and a following GTE data transfer SHALL observe the result once that latency has elapsed.

#### Scenario: RTPS

- **WHEN** the CPU executes `RTPS`
- **THEN** the step consumes fifteen cycles

#### Scenario: NCLIP

- **WHEN** the CPU executes `NCLIP`
- **THEN** the step consumes eight cycles

#### Scenario: NCDT

- **WHEN** the CPU executes `NCDT`
- **THEN** the step consumes forty-four cycles

### Requirement: Instruction fetch cost follows the memory region

An instruction fetched from a cached region (KUSEG or KSEG0) SHALL cost one cycle, while an instruction fetched through KSEG1 SHALL cost its region's access cost. Cache refill and line-fill timing SHALL NOT be modeled.

#### Scenario: BIOS reset fetch

- **WHEN** the CPU fetches an instruction from the BIOS ROM through KSEG1
- **THEN** the fetch contributes the BIOS access cost

#### Scenario: Cached RAM loop

- **WHEN** the CPU executes a loop from KUSEG or KSEG0 RAM
- **THEN** each fetch costs one cycle

### Requirement: A pending load completes before exception handling

A load whose delay slot has not run when an exception is taken SHALL complete during exception handling. The destination register SHALL hold the loaded value when the handler saves the context, and the delay slot re-executed after the handler returns SHALL observe that value. A load that raises the exception itself SHALL NOT write its destination register.

#### Scenario: Interrupt between a load and its delay slot

- **WHEN** an interrupt is taken immediately after a load, before its delay slot executes
- **THEN** the loaded value is written to the destination register before the handler runs and the re-executed delay slot sees it

#### Scenario: Faulting load

- **WHEN** the load itself takes an address or bus error
- **THEN** no value is written to the destination register

### Requirement: Isolated accesses use the BCC-selected cache storage

With cache isolation enabled, loads and stores SHALL access the i-cache storage
selected by BCC. Address bits 11-2 select the code word and bits 11-4 the tag
line. With `IS1` clear, stores write nothing and loads return the code word left
by an earlier isolated store. With `IS1` set, `TAG` selects tag storage,
otherwise code-word storage. Isolated loads apply the normal width extraction
and sign extension.

#### Scenario: Code-word readback

- **WHEN** an isolated store leaves a value in code-word storage and a later
  isolated load reads the same index with `IS1` set and `TAG` clear
- **THEN** the load returns that value, extracted and sign-extended for its
  width

#### Scenario: IS1 clear

- **WHEN** `IS1` is clear and the CPU executes an isolated store
- **THEN** the store does not change code-word or tag storage

#### Scenario: Halfword and byte stores write the whole register

- **WHEN** an isolated halfword or byte store executes
- **THEN** the whole register value is written to the selected cache storage

### Requirement: Isolated tag reads expose valid and match bits

An isolated tag read SHALL return the per-word valid bits in bits 3-0 and SHALL
set bit 4 when the stored address field matches the read address.

#### Scenario: Tag mode readback

- **WHEN** an isolated store writes tag memory and a later isolated load reads
  the same line in tag mode
- **THEN** the load returns the valid bits in bits 3-0 and sets bit 4 when the
  stored address field matches the load address
