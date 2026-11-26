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

### Requirement: Byte transfers exchange in the service pass

Writing DR SHALL exchange the byte with the addressed device in the same service
pass. The device reply SHALL be readable immediately from DR; no baud-rate delay
applies. Reading STAT SHALL NOT repeat or complete the exchange, and an `I_STAT`
acknowledge SHALL NOT change device state.

#### Scenario: Response is immediate

- **WHEN** software writes an address byte and reads DR
- **THEN** the reply is already available

#### Scenario: Baud rate does not gate the exchange

- **WHEN** software writes DR with any BAUD value
- **THEN** the reply is available without waiting for a programmed transfer window

#### Scenario: Status read does not repeat the exchange

- **WHEN** software reads STAT between two DR writes
- **THEN** the device state advances only on the DR writes

#### Scenario: Reply is immediate but the request is not

- **WHEN** software writes an address byte and reads DR
- **THEN** the reply is already available, and interrupt source 7 is not
  requested until the controller transfer window has elapsed

### Requirement: A device reply drives /ACK until it is read or acknowledged

The emulator SHALL report the device's `/ACK` in STAT bit 7. Reading STAT SHALL
clear that latch. A reply that does not assert `/ACK` SHALL end the packet and
release the selected device.

#### Scenario: ACK after a matching address

- **WHEN** a device matches the address byte and expects another byte
- **THEN** STAT bit 7 reads one

#### Scenario: Status read clears the latch

- **WHEN** software reads STAT after a device asserted `/ACK`
- **THEN** the next STAT read shows bit 7 clear unless a new reply asserted it

#### Scenario: Final byte releases the device

- **WHEN** a device sends the last byte of a packet
- **THEN** it does not assert `/ACK` and the next address byte starts a new packet

### Requirement: The controller request follows the controller transfer window

When a device asserts `/ACK`, the emulator SHALL start a controller request
window of `SIO0_TRANSFER_CYCLES` (about 1500 cycles) counted from the DR write.
The request SHALL be raised only after the window elapses and SHALL remain
asserted until software writes CTRL bit 4 or resets the port.

#### Scenario: Request after the transfer window

- **WHEN** a device acknowledges a byte
- **THEN** interrupt source 7 is not requested until about 1500 cycles after
  the DR write, and is requested once the window elapses

#### Scenario: Stale acknowledge does not cancel the request

- **WHEN** software writes CTRL bit 4 or clears `I_STAT` bit 7 about 400 cycles
  after the byte, before the window elapses
- **THEN** the request still arrives when the window elapses

#### Scenario: Request is sticky

- **WHEN** software clears `I_STAT` bit 7 without writing CTRL bit 4
- **THEN** the request returns on a later service pass

#### Scenario: CTRL bit 4 clears it

- **WHEN** software writes CTRL bit 4
- **THEN** the request and STAT bit 9 clear

#### Scenario: Each acknowledged byte starts a window

- **WHEN** a later byte asserts `/ACK`
- **THEN** a new window starts and the request is raised again after it
  elapses; a final byte that does not assert `/ACK` starts no window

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

### Requirement: Both controller ports are populated independently

The machine SHALL allow each of the two SIO0 ports to hold a controller and a
memory card independently. A port with no device SHALL return `FFh` with no
`/ACK` for every byte of a poll. A device in port 2 SHALL answer when CTRL bit
13 selects that port.

#### Scenario: Controller in port 2

- **WHEN** software selects port 2 and polls address `01h`
- **THEN** the port-2 controller returns `41h`, `5Ah`, and the two button bytes

#### Scenario: Empty port

- **WHEN** software polls a port with no device
- **THEN** every byte returns `FFh`, no `/ACK` is asserted, and the firmware sees a timeout

#### Scenario: Card in port 2

- **WHEN** software selects port 2 and sends address `81h`
- **THEN** the port-2 card asserts `/ACK` and accepts a command byte

#### Scenario: Independent devices

- **WHEN** port 1 holds a controller and port 2 holds a card
- **THEN** a port-1 poll reaches only the controller and a port-2 poll with `81h` reaches only the card
