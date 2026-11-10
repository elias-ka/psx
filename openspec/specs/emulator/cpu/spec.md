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

### Requirement: Load results are delayed
A load SHALL make its result available after one subsequent instruction. An instruction that immediately follows a load and reads the loaded register SHALL observe the previous register value.

#### Scenario: Immediate use of a loaded register
- **WHEN** an instruction immediately follows a load and reads the load destination
- **THEN** it observes the destination register's value from before the load

#### Scenario: Use after the delay
- **WHEN** an instruction after the load delay reads the load destination
- **THEN** it observes the loaded value

### Requirement: Loads and stores honor widths
The CPU SHALL support 8-, 16-, and 32-bit loads and stores, plus the unaligned LWL, LWR, SWL, and SWR semantics, through the memory bus.

#### Scenario: Width-specific store and load
- **WHEN** the CPU stores and reloads 8-, 16-, and 32-bit values
- **THEN** the values round-trip at their respective widths

#### Scenario: Unaligned word access
- **WHEN** the CPU executes LWL, LWR, SWL, or SWR
- **THEN** the affected bytes match the documented merge semantics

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

### Requirement: Interrupts follow COP0 state
The CPU SHALL take an interrupt exception when a pending interrupt is enabled by COP0 status.

#### Scenario: Enabled pending interrupt
- **WHEN** an interrupt is pending and enabled by COP0 status
- **THEN** the CPU takes the interrupt exception before executing the next instruction

#### Scenario: Masked pending interrupt
- **WHEN** an interrupt is pending but disabled by COP0 status
- **THEN** the CPU continues executing without taking the interrupt exception

### Requirement: Cache isolation suppresses stores
When cache isolation is enabled, stores SHALL NOT modify main memory. Loads and instruction fetch SHALL follow the documented isolated-cache behavior.

#### Scenario: Store while isolated
- **WHEN** the CPU executes a store while cache isolation is enabled
- **THEN** main memory is not modified

#### Scenario: Isolation disabled
- **WHEN** cache isolation is disabled and the CPU executes a store
- **THEN** the store reaches the bus and updates its target

### Requirement: CPU steps one instruction at a time
The CPU SHALL expose a step operation that executes one instruction and reports the retired instruction address.

#### Scenario: Step a single instruction
- **WHEN** the CPU is stepped once
- **THEN** exactly one instruction is executed and the prior program counter is reported
