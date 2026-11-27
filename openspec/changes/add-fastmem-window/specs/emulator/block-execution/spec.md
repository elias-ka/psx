# Spec Delta

## MODIFIED Requirements

### Requirement: Cache invalidation follows the guest flush contract

A write to the cache-control register at `FFFE0130h`, a bus mapping change, a
machine reset, or a host-side program load SHALL invalidate cached blocks,
except that a cache-control flush MAY revalidate a block in place when its
instruction words and bus mapping are unchanged. Writes to RAM alone SHALL NOT
invalidate, matching the hardware contract that software flushes after modifying
code. ps1_docs/kernelbios/file-execute-and-flush-cache.md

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

#### Scenario: Flush with unchanged words

- **WHEN** software writes the cache-control register without changing the block's instructions
- **THEN** the block may be reused and subsequent fetches execute the same instructions

## ADDED Requirements

### Requirement: Fastmem accesses match checked accesses

An access performed through the guest window SHALL return or store the same value
and consume the same cycles as the checked bus path, including RAM mirrors, BIOS
reads, alignment faults, and load-delay behavior.

#### Scenario: RAM load and store

- **WHEN** a generated RAM load or store runs through the window
- **THEN** the value or memory effect and the consumed cycles match the checked path

#### Scenario: RAM mirror alias

- **WHEN** the same physical RAM byte is accessed through a mirror alias
- **THEN** the window and the checked path observe the same value

#### Scenario: BIOS read

- **WHEN** a generated read targets BIOS ROM
- **THEN** the value matches the checked path and the consumed cycles include the documented ROM cost

#### Scenario: Misaligned access

- **WHEN** a generated access is misaligned for its width
- **THEN** it faults and raises the documented address exception rather than performing a host access

### Requirement: A fastmem fault preserves the guest access

A window fault on a generated access SHALL patch that callsite to a checked slow
path, resume the same guest instruction, and complete exactly one access. The
fault SHALL NOT skip, duplicate, or partially apply the instruction.

#### Scenario: First I/O access

- **WHEN** a generated access first targets an I/O register
- **THEN** it faults once, the callsite is patched, subsequent executions use the checked path, and the value and cycles match the interpreter

#### Scenario: Unmapped or KSEG2 access

- **WHEN** a generated access targets an unmapped address or KSEG2
- **THEN** the checked path raises the documented bus error and the host does not terminate

#### Scenario: BIOS write

- **WHEN** a generated store targets BIOS
- **THEN** the checked path discards the write without modifying BIOS

#### Scenario: Single application

- **WHEN** a faulting store is resumed through the slow path
- **THEN** the store is applied exactly once and no earlier partial effect remains

### Requirement: Fastmem patch state follows mapping generations

A pure guest flush MAY keep compiled code and patched callsites when the block
words and mapping are unchanged. A mapping change SHALL discard both.

#### Scenario: Pure flush with unchanged code

- **WHEN** software flushes the cache without changing instructions or mappings
- **THEN** compiled code may be reused and already-patched callsites do not fault again

#### Scenario: Mapping change

- **WHEN** the RAM or BIOS mirror mapping changes
- **THEN** compiled code built under the old mapping is discarded and patch marks are cleared

### Requirement: Fastmem falls back when unavailable

When the window is disabled or unavailable, the JIT SHALL use the checked fast
path and all suites SHALL pass.

#### Scenario: Fastmem disabled

- **WHEN** fastmem is disabled at run time
- **THEN** the JIT uses the checked fast path and guest state and cycles are unchanged

#### Scenario: No window

- **WHEN** the host cannot provide the window
- **THEN** the JIT uses the checked fast path

#### Scenario: JIT disabled

- **WHEN** the JIT is disabled
- **THEN** the window is not required for correct execution

#### Scenario: Paranoid verification

- **WHEN** the block cache's paranoid verification is enabled
- **THEN** fastmem patching is bypassed so the verification sees checked accesses

### Requirement: Fastmem preserves device and observation boundaries

Fastmem SHALL NOT change block termination: a device-register store still sets
the immediate boundary and ends the block, a cache-flush store still ends the
block, and observation PCs, interrupt checks, and deadline checks are unchanged.

#### Scenario: Device-register store

- **WHEN** a generated store targets a device register
- **THEN** the device effect is applied, the block exits after the store, and the machine services the effect before the next block

#### Scenario: Cache-flush store

- **WHEN** a generated store targets the cache-control register
- **THEN** the block exits and the next instruction is fetched from the new code

#### Scenario: RAM store

- **WHEN** a generated store targets RAM
- **THEN** the block continues and no device boundary is raised

#### Scenario: Observation and interrupt checks

- **WHEN** a JIT block starts at an observation PC or with a pending interrupt
- **THEN** the existing stop and exception behavior is preserved
