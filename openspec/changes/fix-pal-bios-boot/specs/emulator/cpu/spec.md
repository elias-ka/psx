# Spec Delta

## ADDED Requirements

### Requirement: Relocated RAM faults report the executed instruction

The CPU SHALL report a reserved-instruction fault from relocated BIOS RAM at
the instruction that raised it, recording that instruction's address in EPC and
setting `CAUSE.BD` when the fault is in a branch delay slot. Exception entry
SHALL NOT replace the faulting address with a return or jump target.

#### Scenario: Reserved instruction in relocated RAM

- **WHEN** the CPU executes an invalid word at `0x8005A2F4` in relocated BIOS RAM
- **THEN** `CAUSE` records a reserved-instruction exception and `EPC` is `0x8005A2F4`

#### Scenario: Reserved instruction in a delay slot

- **WHEN** the invalid word is executed in a branch delay slot
- **THEN** `CAUSE.BD` is set and `EPC` names the branch instruction

#### Scenario: Exception vector entry

- **WHEN** the reserved-instruction exception is taken
- **THEN** execution enters the exception vector at `0x80000080`

#### Scenario: Fault is not hidden by the A0 handler

- **WHEN** the faulting instruction is followed by the BIOS A0(40h) SystemError path
- **THEN** the recorded `EPC` remains the original faulting instruction, not the A0 dispatch address
