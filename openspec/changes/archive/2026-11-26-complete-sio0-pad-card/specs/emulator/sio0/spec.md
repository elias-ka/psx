# Spec Delta

## REMOVED Requirements

### Requirement: Byte transfers complete after a deferred delay

**Reason**: SIO0 exchanges the byte with the addressed device in the same
service pass; there is no baud-rate transfer window. The firmware-visible
timing it depends on is the controller request, which the added requirement
below defers by a cycle window.

**Migration**: See "Byte transfers exchange in the service pass" and "The
controller request follows the controller transfer window".

### Requirement: The selected device drives /ACK and the sticky interrupt flag

**Reason**: Replaced by the reply/ACK and sticky-request requirements below.

**Migration**: See "A device reply drives /ACK until it is read or acknowledged"
and "The controller request follows the controller transfer window".

### Requirement: Receiving a byte raises controller interrupt source 7

**Reason**: The request is no longer gated by the ACK interrupt enable; it is a
sticky request raised after a controller transfer window and re-raised every
service pass.

**Migration**: See "The controller request follows the controller transfer
window".

## ADDED Requirements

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
