# Spec Delta

## MODIFIED Requirements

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

### Requirement: COP0 exceptions vector correctly
The CPU SHALL take exceptions for interrupts, syscall, break, reserved instruction, coprocessor unusable, address error, overflow, and bus error, updating SR, CAUSE, and EPC and vectoring to the documented handler.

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
- **THEN** CAUSE records the coprocessor-unusable exception

#### Scenario: Exception entry stacks the SR mode bits
- **WHEN** the CPU takes any exception
- **THEN** SR's current interrupt-enable and mode bits receive the previous pair, the previous pair receives the old pair, and the old pair is cleared

## ADDED Requirements

### Requirement: Conditional branch encodings follow PS1 rules

Every `opcode 01h` instruction SHALL behave as a conditional branch: bit 0 of the
`rt` field selects the condition, with 0 branching when `rs` is negative and 1
branching when `rs` is non-negative. The link register SHALL be written when
`(rt & 1Eh) == 10h`, whether or not the branch is taken, and the branch condition
SHALL use `rs`'s value from before the link write.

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

### Requirement: COP0 PRID reports the PS1 processor revision

Reading COP0 register 15 SHALL return the documented PS1 processor revision value
`00000002h` rather than zero. ps1_docs/cpu/cpuspecifications.md

#### Scenario: Read the processor revision

- **WHEN** software moves COP0 register 15 to a general-purpose register
- **THEN** the value read is `00000002h`
