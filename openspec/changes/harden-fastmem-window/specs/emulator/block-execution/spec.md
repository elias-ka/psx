# Spec Delta

## MODIFIED Requirements

### Requirement: Cache invalidation follows the guest flush contract

A write to the cache-control register at `FFFE0130h`, a bus mapping change, a
machine reset, a host-side program load, or a debugger write to RAM SHALL
invalidate cached blocks, except that a cache-control flush MAY revalidate a
block in place when its instruction words and bus mapping are unchanged.
Writes to RAM alone SHALL NOT invalidate, matching the hardware contract that
software flushes after modifying code.
ps1_docs/kernelbios/file-execute-and-flush-cache.md

#### Scenario: Flush after writing code

- **WHEN** software writes new instructions to RAM and then writes the cache-control register
- **THEN** subsequent fetches execute the new instructions

#### Scenario: Write without a flush

- **WHEN** software writes to RAM without writing the cache-control register
- **THEN** already-cached code may continue to execute, as on hardware

#### Scenario: Reset and host load invalidate the cache

- **WHEN** the machine is reset or the host copies a PS-EXE into RAM
- **THEN** no previously cached block is reused for the changed memory

#### Scenario: Debugger write invalidates the cache

- **WHEN** the debugger writes new instructions to RAM while attached
- **THEN** no cached block built from the pre-write words is reused when scheduled execution resumes

#### Scenario: Flush inside a block

- **WHEN** an instruction inside a block writes the cache-control register
- **THEN** the block stops after that instruction and the next instruction is fetched from the new code

#### Scenario: Flush with unchanged words

- **WHEN** software writes the cache-control register without changing the block's instructions
- **THEN** the block may be reused and subsequent fetches execute the same instructions
