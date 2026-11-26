# emulator/interrupts Specification

## Purpose

Defines the interrupt controller that aggregates device interrupt sources into
the CPU's single hardware interrupt line, and the register semantics software
uses to mask and acknowledge them.

## Requirements

### Requirement: Interrupt status and mask registers are memory-mapped

The interrupt controller SHALL expose `I_STAT` at `0x1F801070` and `I_MASK` at
`0x1F801074`. Both registers SHALL use bits 0 through 10 for interrupt sources
and SHALL read bits 11 through 15 as zero.

#### Scenario: Register round trip
- **WHEN** software writes a mask value with supported source bits and reads it back
- **THEN** `I_MASK` returns those bits

#### Scenario: Unsupported status bits read zero
- **WHEN** software reads `I_STAT`
- **THEN** bits 11 through 15 are zero

### Requirement: Interrupt requests latch on a rising edge

An interrupt source SHALL set its `I_STAT` bit when the source changes from
inactive to active. The bit SHALL remain set until software acknowledges it,
even if the source becomes inactive.

#### Scenario: Source requests an interrupt
- **WHEN** a device raises interrupt source 3
- **THEN** `I_STAT` bit 3 reads one

#### Scenario: Request remains pending
- **WHEN** a source raises an interrupt and then becomes inactive
- **THEN** `I_STAT` bit 3 remains set

#### Scenario: Repeated active source does not clear the request
- **WHEN** a source requests an interrupt twice without an acknowledge
- **THEN** `I_STAT` keeps the request set

### Requirement: Writing zero to I_STAT acknowledges a source

Writing `I_STAT` SHALL clear every status bit whose written value is zero and
SHALL leave every bit whose written value is one unchanged.

#### Scenario: Acknowledge one source
- **WHEN** bit 3 is set and software writes a value with bit 3 zero
- **THEN** bit 3 clears and other set bits remain unchanged

#### Scenario: Writing one does not set a status bit
- **WHEN** software writes one to a clear `I_STAT` bit
- **THEN** that bit remains zero

### Requirement: The CPU interrupt line follows status and mask

The controller SHALL assert the CPU hardware interrupt line exactly when
`(I_STAT & I_MASK)` is nonzero. Asserting the line SHALL set COP0 `CAUSE`
bit 10, and deasserting it SHALL clear that bit.

#### Scenario: Enabled request asserts the line
- **WHEN** an `I_STAT` bit is set and its `I_MASK` bit is set
- **THEN** COP0 `CAUSE` bit 10 reads one

#### Scenario: Masked request does not assert the line
- **WHEN** an `I_STAT` bit is set but its `I_MASK` bit is clear
- **THEN** COP0 `CAUSE` bit 10 reads zero

#### Scenario: Acknowledge deasserts the line
- **WHEN** the last enabled request is acknowledged
- **THEN** COP0 `CAUSE` bit 10 clears

### Requirement: The interrupt line preserves software interrupt bits

Updating COP0 `CAUSE` bit 10 SHALL preserve the writable software interrupt
bits 8 and 9.

#### Scenario: Software interrupt bits survive a hardware update
- **WHEN** bit 8 is set and the hardware interrupt line changes state
- **THEN** bit 8 retains its value

### Requirement: Reset clears interrupt state

Creating or resetting a machine SHALL clear both `I_STAT` and `I_MASK`.

#### Scenario: Reset values
- **WHEN** a machine is reset
- **THEN** `I_STAT` and `I_MASK` read zero and COP0 `CAUSE` bit 10 is clear

### Requirement: Acknowledgement is controller-only

The interrupt controller SHALL treat an `I_STAT` write as a status-register
operation only. Acknowledging one source SHALL NOT change any device state,
complete a transfer, or request the same source again. Other pending source bits
SHALL remain unchanged.

#### Scenario: Acknowledge while a controller transfer is active

- **WHEN** software clears `I_STAT` bit 7 while an SIO0 transfer is still in flight
- **THEN** the transfer remains in flight and the acknowledge does not request bit 7 again

#### Scenario: Acknowledge one source leaves others pending

- **WHEN** `I_STAT` bits 0 and 3 are set and software writes a value with bit 3 clear
- **THEN** bit 3 clears and bit 0 remains set

#### Scenario: A later device edge can request again

- **WHEN** software acknowledges bit 7 and the controller later asserts `/ACK` for a new byte
- **THEN** that new edge sets `I_STAT` bit 7 again

### Requirement: VBlank delivery is independent of controller requests

The interrupt controller SHALL keep the VBlank request pending until software
acknowledges `I_STAT` bit 0. A controller request or a controller acknowledge
SHALL NOT clear, suppress, or preempt the VBlank request, and the guest's
VBlank handler SHALL observe one VBlank request per field.

#### Scenario: Controller acknowledge leaves VBlank pending

- **WHEN** `I_STAT` bits 0 and 7 are set and software writes a value that clears bit 7
- **THEN** bit 7 clears, bit 0 remains set, and the VBlank request is still pending

#### Scenario: Controller handling does not consume VBlank

- **WHEN** the controller handler runs while a VBlank request is pending
- **THEN** the guest VBlank handler still runs for that field

#### Scenario: VBlank is acknowledged once per field

- **WHEN** the guest acknowledges `I_STAT` bit 0 for a field
- **THEN** the next field's VBlank request sets bit 0 again

#### Scenario: Masked controller request does not block VBlank

- **WHEN** `I_MASK` enables bit 0 but not bit 7 and both sources request an interrupt
- **THEN** the CPU interrupt line follows bit 0 and the VBlank handler is delivered
