# Spec Delta

## MODIFIED Requirements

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

## ADDED Requirements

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
