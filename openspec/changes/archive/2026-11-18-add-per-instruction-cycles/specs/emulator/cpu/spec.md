# Spec Delta

## ADDED Requirements

### Requirement: Instructions consume their documented cycles

Every instruction SHALL consume a documented number of CPU cycles. Integer
ALU, branch, jump, and coprocessor-move instructions SHALL issue in one cycle,
while a load SHALL add the accessed region's cost. A load from the scratchpad
SHALL cost 1 cycle, on-die I/O 5, main RAM 7, and BIOS ROM 27 (or 33 when the
CD-ROM timing configuration is active). Stores SHALL issue in one cycle through
the write queue.

#### Scenario: Integer instruction

- **WHEN** the CPU executes a NOP or an integer ALU instruction
- **THEN** it consumes one cycle

#### Scenario: Main RAM load

- **WHEN** the CPU executes a load from main RAM
- **THEN** it consumes seven cycles

#### Scenario: On-die I/O load

- **WHEN** the CPU executes a load from an on-die register
- **THEN** it consumes five cycles

#### Scenario: Scratchpad and BIOS ROM loads

- **WHEN** the CPU executes a load from the scratchpad or from BIOS ROM
- **THEN** it consumes one cycle or twenty-seven cycles respectively

#### Scenario: Store

- **WHEN** the CPU executes a store to RAM or to a device register
- **THEN** it consumes one cycle

### Requirement: Multiply and divide latency delays result reads

`mult` and `multu` SHALL complete in 6, 9, or 13 cycles according to the
magnitude of `rs`, and `div` and `divu` SHALL complete in 36 cycles. A read of
HI or LO while an operation is busy SHALL stall the CPU until the result is
ready, and a new multiply or divide SHALL replace the pending operation rather
than wait for it.

#### Scenario: Fast and slow multiply

- **WHEN** `mult` runs with an `rs` in the fast range or in the slow range
- **THEN** its result becomes ready after 6 or 13 cycles respectively

#### Scenario: Divide

- **WHEN** `div` or `divu` runs
- **THEN** its result becomes ready after 36 cycles

#### Scenario: Result read stalls

- **WHEN** `mflo` or `mfhi` reads a result that is not ready
- **THEN** the CPU stalls until the operation completes

#### Scenario: Replaced operation

- **WHEN** a multiply or divide starts while a previous one is still busy
- **THEN** the new operation replaces it and its own latency applies

### Requirement: GTE commands consume their latency

A GTE command SHALL consume its documented command latency in addition to its
one-cycle COP2 issue, and a following GTE data transfer SHALL observe the
result once that latency has elapsed.

#### Scenario: RTPS

- **WHEN** the CPU executes `RTPS`
- **THEN** the step consumes fifteen cycles

#### Scenario: NCLIP

- **WHEN** the CPU executes `NCLIP`
- **THEN** the step consumes eight cycles

#### Scenario: NCDT

- **WHEN** the CPU executes `NCDT`
- **THEN** the step consumes forty-four cycles

### Requirement: Instruction fetch cost follows the memory region

An instruction fetched from a cached region (KUSEG or KSEG0) SHALL cost one
cycle, while an instruction fetched through KSEG1 SHALL cost its region's access
cost. Cache refill and line-fill timing SHALL NOT be modeled.

#### Scenario: BIOS reset fetch

- **WHEN** the CPU fetches an instruction from the BIOS ROM through KSEG1
- **THEN** the fetch contributes the BIOS access cost

#### Scenario: Cached RAM loop

- **WHEN** the CPU executes a loop from KUSEG or KSEG0 RAM
- **THEN** each fetch costs one cycle

### Requirement: A pending load completes before exception handling

A load whose delay slot has not run when an exception is taken SHALL complete
during exception handling. The destination register SHALL hold the loaded value
when the handler saves the context, and the delay slot re-executed after the
handler returns SHALL observe that value. A load that raises the exception
itself SHALL NOT write its destination register.

#### Scenario: Interrupt between a load and its delay slot

- **WHEN** an interrupt is taken immediately after a load, before its delay slot
  executes
- **THEN** the loaded value is written to the destination register before the
  handler runs and the re-executed delay slot sees it

#### Scenario: Faulting load

- **WHEN** the load itself takes an address or bus error
- **THEN** no value is written to the destination register

## MODIFIED Requirements

### Requirement: CPU steps one instruction at a time

The CPU SHALL expose a step operation that executes one instruction and reports
the cycles that instruction consumed.

#### Scenario: Step a single instruction

- **WHEN** the CPU is stepped once
- **THEN** exactly one instruction is executed and the step reports the cycles it
  consumed
