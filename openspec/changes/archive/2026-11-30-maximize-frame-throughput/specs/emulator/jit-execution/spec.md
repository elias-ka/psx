# Spec Delta

## ADDED Requirements

### Requirement: JIT chains compiled blocks without a runner round trip

While a scheduled run has no device deadline, observation PC, interrupt, or
budget boundary pending, the JIT SHALL resolve a compiled RAM successor from the
code cache and enter it directly. A non-RAM successor, an uncompiled block, an
observation PC, or a pending boundary SHALL still return to the scheduled runner
and use the existing resolver.

#### Scenario: Hot loop
- **WHEN** a compiled block's successor is another compiled RAM block and no boundary is due
- **THEN** control transfers directly to the successor without a return to the scheduled runner

#### Scenario: Deadline reached
- **WHEN** the cycle budget for the scheduled run is exhausted at a block boundary
- **THEN** the JIT stops at the boundary and reports the consumed cycles

#### Scenario: Observation PC
- **WHEN** the next block would start at a registered observation PC
- **THEN** no compiled successor is entered and the scheduled runner observes the PC

#### Scenario: Uncompiled successor
- **WHEN** the successor block is not compiled yet
- **THEN** the existing cold-path resolver runs it through the block interpreter and the hot threshold still applies

#### Scenario: Interrupt pending
- **WHEN** an interrupt is pending at a block boundary
- **THEN** control returns to the runner so the exception is taken before the successor executes

### Requirement: JIT mid-block stops preserve interpreter pc state

A JIT block that stops after a device-register store, a cache-flush store, or an
exception SHALL leave `pc`, `next_pc`, `current_pc`, `in_delay_slot`,
`delay_next`, and the exception flag equal to block-interpreter execution of the
same instructions.

#### Scenario: Device store in a straight-line block
- **WHEN** an instruction inside a JIT block stores to a device register
- **THEN** the block stops after the store with `pc` addressing the next instruction and the device effect already applied

#### Scenario: Device store in a delay slot
- **WHEN** a store in a branch delay slot reaches a device register
- **THEN** the block stops with `pc` set to the branch target or fall-through exactly as the block interpreter leaves it

#### Scenario: Faulting access
- **WHEN** a generated load or store faults
- **THEN** the block stops with the exception state and program counters matching block-interpreter execution

#### Scenario: Branch fall-through
- **WHEN** a JIT block ends with a not-taken conditional branch and its delay slot
- **THEN** the successor pc is the instruction after the delay slot, matching block-interpreter execution

### Requirement: JIT hot-path throughput floor

On the reference machine, the documented ALU workload executed through the JIT
path SHALL reach at least 200 million emulated cycles per second, measured with
the headless benchmark in a Release build.

#### Scenario: Reference ALU workload
- **WHEN** the benchmark runs the documented ALU workload through the JIT path
- **THEN** the reported rate is at least 200 million emulated cycles per second

#### Scenario: Differential suites still pass
- **WHEN** the JIT state bookkeeping or chaining changes
- **THEN** the JIT differential tests, the CPU conformance suites, and the game benchmark all complete without a state divergence
