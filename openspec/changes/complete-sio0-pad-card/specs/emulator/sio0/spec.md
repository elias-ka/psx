# Spec Delta

## MODIFIED Requirements

### Requirement: Byte transfers complete after a deferred delay

Writing DR SHALL start a transfer instead of completing it synchronously. The
transfer SHALL complete after eight bit times at the programmed BAUD rate, so a
larger BAUD value delays completion proportionally. The received byte SHALL
become observable when the transfer completes. An `I_STAT` acknowledge or a
status read SHALL NOT complete the transfer or change device state. Until
software programs BAUD, the post-reset value SHALL be used.

#### Scenario: Response is not immediate

- **WHEN** software writes a data byte and immediately reads the status register
- **THEN** the receive-ready flag is still clear

#### Scenario: Response arrives before the timeout

- **WHEN** a device answers a data byte
- **THEN** the receive-ready flag becomes observable within the firmware's
  `/ACK` wait window

#### Scenario: Interrupt acknowledge does not complete the transfer

- **WHEN** software acknowledges `I_STAT` bit 7 while a transfer is still in flight
- **THEN** the transfer remains active until its deferred delay elapses and the
  transfer engine reports completion

#### Scenario: Baud rate sets the transfer window

- **WHEN** software doubles the programmed BAUD rate and repeats the same transfer
- **THEN** the byte completes in half the cycles

#### Scenario: Status reads do not advance the transfer

- **WHEN** software reads STAT repeatedly while a transfer is in flight
- **THEN** the transfer still completes only when its delay elapses

### Requirement: The selected device drives /ACK and the sticky interrupt flag

The emulator SHALL report the live `/ACK` input in STAT bit 7. The addressed
device SHALL assert `/ACK` after its own delay had elapsed from the completed
byte: about 450 cycles for a controller and about 170 cycles for a memory card.
The emulator SHALL latch an interrupt request in STAT bit 9. The sticky bit
SHALL clear only through CTRL bit 4 or a port reset, and starting the next
transfer SHALL release `/ACK`.

#### Scenario: ACK asserted after a matching address

- **WHEN** a device matches the address byte and expects another byte
- **THEN** STAT bit 7 and STAT bit 9 both read one after the device ACK delay

#### Scenario: ACK is not simultaneous with the byte

- **WHEN** the receive-ready flag first becomes set
- **THEN** STAT bit 7 is still clear until the device ACK delay elapses

#### Scenario: ACK released by the next byte

- **WHEN** software writes the next data byte
- **THEN** STAT bit 7 clears until that transfer completes

#### Scenario: Acknowledge clears the sticky request

- **WHEN** software writes CTRL with bit 4 set
- **THEN** STAT bit 9 clears

### Requirement: Receiving a byte raises controller interrupt source 7

When a device asserts `/ACK` and CTRL bit 12 (ACK interrupt enable) is set, the
emulator SHALL set interrupt status bit 7 once for that byte. The last byte of a
packet SHALL NOT assert `/ACK` or set the interrupt. Clearing `I_STAT` bit 7
SHALL NOT request bit 7 again for the same byte; a later `/ACK` edge for a new
byte SHALL request it again.

#### Scenario: Intermediate byte requests an interrupt

- **WHEN** a device asserts `/ACK` after a byte and CTRL bit 12 is set
- **THEN** `I_STAT` bit 7 is set

#### Scenario: ACK interrupt disabled

- **WHEN** a device asserts `/ACK` after a byte and CTRL bit 12 is clear
- **THEN** `I_STAT` bit 7 is not set, while STAT bit 7 still reports `/ACK`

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

## ADDED Requirements

### Requirement: The interrupt request also reports transmit and receive conditions

The emulator SHALL set STAT bit 9 when a receive-ready condition satisfies the
RX interrupt mode and CTRL bit 11 (RX interrupt enable), and when software
writes DR while CTRL bit 10 (TX interrupt enable) is set. CTRL bit 4 and a port
reset SHALL clear the shared request regardless of its source.

#### Scenario: Receive interrupt enable

- **WHEN** a byte becomes available and CTRL bit 11 is set
- **THEN** STAT bit 9 reads one

#### Scenario: Transmit interrupt enable

- **WHEN** software writes DR while CTRL bit 10 is set
- **THEN** STAT bit 9 reads one

#### Scenario: Shared request clears once

- **WHEN** software writes CTRL bit 4 after an RX- or TX-sourced request
- **THEN** STAT bit 9 clears until a new enabled condition occurs
