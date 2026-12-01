# Spec Delta

## RENAMED Requirements

- FROM: `### Requirement: JIT executes only eligible RAM blocks`
- TO: `### Requirement: JIT executes only eligible cached blocks`

## MODIFIED Requirements

### Requirement: JIT executes only eligible cached blocks

The JIT SHALL execute only blocks built from main RAM or read-only BIOS ROM that
contain no observation PC and no unresolved load-delay state at the block
boundary. Main-RAM blocks SHALL exclude the first 64 KiB of physical RAM. Every
fetch from the scratchpad, I/O, or another non-cacheable region SHALL use the
existing single-step or block-interpreter path.

#### Scenario: Eligible RAM block

- **WHEN** the next block was built from main RAM and contains no observation PC or boundary pending load
- **THEN** the JIT may execute it after the hot threshold

#### Scenario: Eligible BIOS ROM block

- **WHEN** the next block was built from read-only BIOS ROM and contains no observation PC or boundary pending load
- **THEN** the JIT may execute it after the hot threshold and the block charges the fetch cost of the BIOS address it was built from

#### Scenario: Non-RAM fetch

- **WHEN** the next instruction is fetched from the scratchpad, I/O, or a region that is neither main RAM nor BIOS ROM
- **THEN** the existing single-step or block-interpreter path executes it and no JIT block is entered

#### Scenario: Observation PC

- **WHEN** the next instruction is a registered observation PC
- **THEN** the scheduled run stops before executing it and the JIT is not entered

#### Scenario: Delay-slot entry or debug run

- **WHEN** execution starts in a branch delay slot or a debug client is attached
- **THEN** the precise single-step path executes and the JIT is inactive

### Requirement: JIT chains compiled blocks without a runner round trip

While a scheduled run has no device deadline, observation PC, interrupt, or
budget boundary pending, the JIT SHALL resolve a compiled RAM or BIOS successor
from the code cache and enter it directly. A non-cacheable successor, an
uncompiled block, an observation PC, or a pending boundary SHALL still return to
the scheduled runner and use the existing resolver. A cached successor whose
tag, mapping, or generation no longer matches SHALL fall back to the resolver
instead of executing stale code.

#### Scenario: Hot loop

- **WHEN** a compiled block's successor is another compiled RAM or BIOS block and no boundary is due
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

#### Scenario: Stale predicted successor

- **WHEN** a block's predicted successor no longer matches the next guest pc or its generation
- **THEN** the JIT resolves the successor again and does not execute the stale block

### Requirement: JIT hot-path throughput floor

On the reference machine, the documented ALU workload executed through the JIT
path SHALL reach at least 350 million emulated cycles per second, measured with
the headless benchmark in a Release build. The documented game workload SHALL
reach at least 1.15x the pre-change execution-core throughput recorded in the
change design, counting JIT, block-interpreter, and precise cycles together.

#### Scenario: Reference ALU workload

- **WHEN** the benchmark runs the documented ALU workload through the JIT path
- **THEN** the reported rate is at least 350 million emulated cycles per second

#### Scenario: Game CPU throughput

- **WHEN** the benchmark runs the documented game workload with execution-tier attribution enabled
- **THEN** the reported execution-core cycles per wall second are at least 1.15x the pre-change baseline

#### Scenario: Differential suites still pass

- **WHEN** the JIT state bookkeeping, register cache, or chaining changes
- **THEN** the JIT differential tests, the CPU conformance suites, and the game benchmark all complete without a state divergence
