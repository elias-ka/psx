# emulator/sio0 Specification

## Purpose

Defines the SIO0 serial port used by the controller and memory card sockets: its
register block, deferred byte transfers, `/ACK` and interrupt reporting, port
selection, and the digital controller protocol.

## Requirements

### Requirement: SIO0 registers are memory-mapped

The emulator SHALL expose SIO0 data at `0x1F801040`, status at `0x1F801044`,
mode at `0x1F801048`, control at `0x1F80104A`, and baud rate at `0x1F80104E`.
Software SHALL be able to read back the written mode, control, and baud
registers, and unused SIO0 offsets SHALL have no side effects.

#### Scenario: Register round trip

- **WHEN** software writes MODE, CTRL, and BAUD and reads them back
- **THEN** each register returns the value written

#### Scenario: Byte access to the data register

- **WHEN** software stores or loads the data register with an 8-bit access
- **THEN** the access reaches the SIO0 transfer engine as a single data byte

### Requirement: Byte transfers complete after a deferred delay

Writing DR SHALL start a transfer instead of completing it synchronously. The
transfer SHALL complete only after its deferred delay has elapsed. The received
byte and the `/ACK` level SHALL become observable no earlier than the firmware's
stale-interrupt acknowledge and before its `/ACK` timeout, so a pending request
is not cleared before it can be observed. An `I_STAT` acknowledge SHALL NOT
complete the transfer or change device state.

#### Scenario: Response is not immediate

- **WHEN** software writes a data byte and immediately reads the status register
- **THEN** the receive-ready flag is still clear

#### Scenario: Response arrives before the timeout

- **WHEN** a device answers a data byte
- **THEN** the receive-ready flag and `/ACK` become observable within the
  firmware's `/ACK` wait window

#### Scenario: Interrupt acknowledge does not complete the transfer

- **WHEN** software acknowledges `I_STAT` bit 7 while a transfer is still in flight
- **THEN** the transfer remains active until its deferred delay elapses and the
  transfer engine reports completion

### Requirement: The selected device drives /ACK and the sticky interrupt flag

The emulator SHALL report the live `/ACK` input in STAT bit 7 and latch an
interrupt request in STAT bit 9. The sticky bit SHALL clear only through CTRL
bit 4 or a port reset, and starting the next transfer SHALL release `/ACK`.

#### Scenario: ACK asserted after a matching address

- **WHEN** a device matches the address byte and expects another byte
- **THEN** STAT bit 7 and STAT bit 9 both read one

#### Scenario: ACK released by the next byte

- **WHEN** software writes the next data byte
- **THEN** STAT bit 7 clears until that transfer completes

#### Scenario: Acknowledge clears the sticky request

- **WHEN** software writes CTRL with bit 4 set
- **THEN** STAT bit 9 clears

### Requirement: Receiving a byte raises controller interrupt source 7

When a device asserts `/ACK`, the emulator SHALL set interrupt status bit 7 once
for that byte. The last byte of a packet SHALL NOT assert `/ACK` or set the
interrupt. Clearing `I_STAT` bit 7 SHALL NOT request bit 7 again for the same
byte; a later `/ACK` edge for a new byte SHALL request it again.

#### Scenario: Intermediate byte requests an interrupt

- **WHEN** a device asserts `/ACK` after a byte
- **THEN** `I_STAT` bit 7 is set

#### Scenario: Final byte stays quiet

- **WHEN** the device sends the last byte of a packet
- **THEN** `I_STAT` bit 7 is not newly set

#### Scenario: Software acknowledges the interrupt

- **WHEN** software writes `I_STAT` with bit 7 clear
- **THEN** bit 7 clears, the device protocol continues unchanged, and the same
  byte does not request bit 7 again

#### Scenario: A later byte requests again

- **WHEN** the device asserts `/ACK` for a following byte
- **THEN** `I_STAT` bit 7 is set again

### Requirement: Port select and /CS frame each transaction

CTRL bit 13 SHALL select the addressed controller port. CTRL bit 1 SHALL assert
`/CS`, and a falling edge of `/CS` SHALL reset the addressed device's packet so
the next received byte is treated as a device address.

#### Scenario: Consecutive polls start clean

- **WHEN** software asserts `/CS`, completes a poll, releases `/CS`, and asserts it again
- **THEN** the next byte is interpreted as an address byte

#### Scenario: Port isolation

- **WHEN** software selects port 2 and transfers bytes
- **THEN** devices in port 1 do not respond

### Requirement: A digital controller answers in slot 1

A digital controller SHALL accept address `01h`, reply to command `42h` with
`41h`, `5Ah`, the low button byte, and the high button byte, and then stop
asserting `/ACK`. A device that does not match the address SHALL NOT answer.

#### Scenario: Standard poll

- **WHEN** software polls `01h`, `42h`, and three following bytes
- **THEN** it receives `41h`, `5Ah`, and a two-byte button halfword

#### Scenario: No controller in the port

- **WHEN** software polls an address with no matching device
- **THEN** the transfer produces no `/ACK` and the firmware observes a timeout

### Requirement: Host input is sampled once per poll

The emulator SHALL sample the host controller state once per accepted
controller address and SHALL use that sample for every button byte of the
resulting poll. A press SHALL read as a zero bit in the button halfword.

#### Scenario: Consistent button bytes

- **WHEN** the host changes button state while a poll is in progress
- **THEN** the poll returns the state sampled at its address byte

#### Scenario: Pressed button

- **WHEN** the host holds a controller button during a poll
- **THEN** the corresponding bit in the returned halfword is zero

### Requirement: Reset restores the port to its power-on state

Writing CTRL with bit 6 set SHALL abort any transfer, empty the receive latch,
clear the sticky interrupt and error flags, and make MODE, CTRL, and BAUD read
as zero until software programs them again.

#### Scenario: Registers read zero after reset

- **WHEN** software writes CTRL bit 6 and reads MODE, CTRL, and BAUD
- **THEN** all three read zero

#### Scenario: Transfers require reprogramming

- **WHEN** software writes DR after a reset without setting CTRL bit 0
- **THEN** no transfer starts

### Requirement: Status reports transmit readiness and receive data

STAT bit 0 and bit 2 SHALL read one when the port can accept another byte, and
STAT bit 1 SHALL read one while a received byte is waiting. Reading DR SHALL
return that byte and clear bit 1.

#### Scenario: Received byte available

- **WHEN** a transfer has completed and software reads STAT
- **THEN** bit 1 is set

#### Scenario: Data register drains the byte

- **WHEN** software reads DR while a byte is waiting
- **THEN** the byte is returned and the next STAT read shows bit 1 clear
