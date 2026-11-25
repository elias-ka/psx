# Spec Delta

## REMOVED Requirements

### Requirement: Byte transfers complete after a deferred delay

**Reason**: SIO0 exchanges the byte with the addressed device in the same
service pass; there is no baud-rate transfer window.

**Migration**: See "Byte transfers exchange in the service pass".

### Requirement: The selected device drives /ACK and the sticky interrupt flag

**Reason**: Replaced by the reply/ACK and sticky-request requirements below.

**Migration**: See "A device reply drives /ACK until it is read or acknowledged"
and "The controller request stays asserted until acknowledged".

### Requirement: Receiving a byte raises controller interrupt source 7

**Reason**: The request is no longer gated by the ACK interrupt enable; it is a
sticky request re-raised every service pass.

**Migration**: See "The controller interrupt follows a device reply".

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

### Requirement: The controller request stays asserted until acknowledged

When a device asserts `/ACK`, the emulator SHALL request interrupt source 7 a
few service passes later and SHALL keep the request asserted, re-raising it on
every pass, until software writes CTRL bit 4 or resets the port. `I_STAT`
acknowledgement SHALL NOT clear the device-side request.

#### Scenario: Request after a reply

- **WHEN** a device acknowledges a byte
- **THEN** interrupt source 7 is requested after a few service passes

#### Scenario: Request is sticky

- **WHEN** software clears `I_STAT` bit 7 without writing CTRL bit 4
- **THEN** the request returns on a later service pass

#### Scenario: CTRL bit 4 clears it

- **WHEN** software writes CTRL bit 4
- **THEN** the request and STAT bit 9 clear
