# Spec Delta

## MODIFIED Requirements

### Requirement: JIT code is scoped to its block generation

Compiled code SHALL remain valid only while its cached block's instruction words
and bus mapping generation match the memory it was built from. A guest flush,
mapping change, reset, host program load, or debugger write SHALL prevent
stale compiled code from executing.

#### Scenario: Guest flush after writing code

- **WHEN** software writes new instructions to RAM and then writes the cache-control register
- **THEN** no compiled code built from the old words executes

#### Scenario: Mapping change

- **WHEN** a RAM or BIOS mirror mapping changes
- **THEN** compiled code built under the old mapping is not entered

#### Scenario: Reset or host program load

- **WHEN** the machine resets or the host copies a PS-EXE into RAM
- **THEN** no previously compiled block is reused for the changed memory

#### Scenario: Debugger write

- **WHEN** the debugger writes new instructions to RAM while attached and scheduled execution later resumes
- **THEN** no compiled block built from the pre-write words executes

#### Scenario: Compilation failure

- **WHEN** code generation or executable-memory allocation fails for a block
- **THEN** that block remains on the block-interpreter path and execution continues

#### Scenario: Mapping change at a block boundary

- **WHEN** the bus mapping generation has changed since a compiled block was built
- **THEN** the successor is resolved through the scheduled runner instead of entering compiled code whose direct accesses were baked under the old mapping

## ADDED Requirements

### Requirement: JIT compilation storage is reclaimed

Executable spans allocated for compiled blocks SHALL be released when their
block is evicted from the code cache or their machine is destroyed. A long run
with repeated block evictions SHALL NOT permanently lose JIT compilation
because dead spans accumulated.

#### Scenario: Eviction reclaims spans

- **WHEN** cached blocks are repeatedly built, compiled, and evicted during a run
- **THEN** spans belonging to evicted blocks are released and later blocks can still be compiled without a full flush

#### Scenario: Machine destruction releases spans

- **WHEN** a machine with compiled blocks is destroyed
- **THEN** its executable spans are released and a later machine can compile blocks again
