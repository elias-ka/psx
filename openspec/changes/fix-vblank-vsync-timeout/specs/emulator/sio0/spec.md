# Spec Delta

## MODIFIED Requirements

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
