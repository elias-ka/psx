# Spec Delta

## ADDED Requirements

### Requirement: The block interpreter has a specialized execution path

Executing a cached block SHALL use a specialized path for common integer,
memory, branch, and jump operations while preserving the same architectural
state and cycles as single-step execution. The specialization SHALL be bounded
to compile-time width/sign memory classes, a local-state runner, and a runner
variant for the presence or absence of side exits; it SHALL NOT introduce a
template instantiation per opcode. `ps1_docs/cpu/cpuspecifications.md`

#### Scenario: Specialized path matches single-step execution

- **WHEN** a cached block containing ALU, shift, logic, immediate, branch, jump, load, and store instructions executes through the specialized path
- **THEN** the general registers, HI/LO, PC, pending-load state, exception state, and consumed cycles match the one-instruction path

#### Scenario: Load width and sign classes

- **WHEN** the block executes `LB`, `LBU`, `LH`, `LHU`, and `LW` at the same address
- **THEN** each instruction returns the value and sign extension that single-step execution produces

#### Scenario: Store width classes

- **WHEN** the block executes `SB`, `SH`, and `SW` at the same address
- **THEN** each instruction writes the same bytes and charges the same cycles as single-step execution

#### Scenario: Helper and exception boundaries synchronize state

- **WHEN** the specialized path reaches a complex operation, a device store, or an instruction that takes an exception
- **THEN** the architectural state visible to the helper or handler matches the one-instruction path at that instruction

#### Scenario: Block shape specialization

- **WHEN** a cached block has no side exits
- **THEN** it executes through the no-side-exit variant and matches single-step state and cycles

#### Scenario: Delay-slot and pending-load rules survive specialization

- **WHEN** a loaded register is read or written in its delay slot, or an `LWL`/`LWR` follows a load to the same register
- **THEN** the specialized path applies the same pending-load commit, cancellation, and merge rules as single-step execution

### Requirement: Interpreter specialization is selected without a semantic mode

The specialized path SHALL serve every scheduled block-interpreter run,
including runs with the JIT disabled, and the one-instruction path SHALL remain
available as the correctness reference. Enabling or disabling the JIT SHALL NOT
change whether the specialized path is used.

#### Scenario: JIT disabled

- **WHEN** the emulator runs a scheduled workload with the JIT disabled
- **THEN** blocks execute through the specialized interpreter and match the one-instruction path state

#### Scenario: JIT enabled fallback

- **WHEN** a cached block is not eligible for host-code compilation or the JIT is unavailable
- **THEN** it executes through the same specialized interpreter path
