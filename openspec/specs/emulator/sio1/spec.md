# emulator/sio1 Specification

## Purpose

Defines the second serial interface, SIO1, so software that polls or programs
the serial port sees a real register block instead of the zeroes it currently
gets from SIO0's address range.

## Requirements

### Requirement: SIO1 registers are memory-mapped

The emulator SHALL decode SIO1 at `1F801050h` (DR), `1F801054h` (SR),
`1F801058h` (MR), `1F80105Ah` (CR), `1F80105Ch` (internal), and `1F80105Eh`
(BR), outside SIO0's `1F801040h..1F80104Fh` range. Software SHALL read back the
written MR, CR, BR, and internal values, and SR SHALL be read-only.

#### Scenario: Register round trip
- **WHEN** software writes MR, CR, and BR and reads them back
- **THEN** each register returns the written value

#### Scenario: SIO0 is unaffected
- **WHEN** software writes and reads SIO1 registers
- **THEN** the SIO0 registers at `1F801040h..1F80104Fh` keep their own values

#### Scenario: SR is read-only
- **WHEN** software writes SR and reads it back
- **THEN** the status bits still report the transmitter state, not the written
  value

### Requirement: SIO1 reports a ready transmitter with no peer

With no serial device attached, SIO1 SHALL report the transmitter ready: SR
bit 0 (TXRDY) and bit 2 (TXU) set, SR bit 1 (RXRDY) clear, and SR bit 8 (CTS)
set so transmission is permitted. Writing a data byte with TXEN set SHALL
complete immediately and leave the transmitter ready; the port SHALL NOT stay
busy or set an error bit.

#### Scenario: Ready status after reset
- **WHEN** software reads SR after reset
- **THEN** TXRDY and TXU read one, RXRDY reads zero, and CTS reads one

#### Scenario: Byte transfer completes
- **WHEN** software sets TXEN, writes a byte to DR, and polls SR
- **THEN** the transmitter reports ready again and no error bit is set

#### Scenario: Nothing is ever received
- **WHEN** software enables RXEN and polls SR
- **THEN** RXRDY stays zero because there is no peer

### Requirement: SIO1 requests interrupt source 8 on transmitter ready

When TXIEN is set and the transmitter is ready, SIO1 SHALL request interrupt
source 8. Writing CR bit 4 (ERRRST) or CR bit 6 (INTRST) SHALL clear the
request. With RXIEN set the port SHALL NOT request an interrupt, because no
data is ever received.

#### Scenario: TX interrupt is requested
- **WHEN** software sets TXIEN and the transmitter is ready
- **THEN** `I_STAT` bit 8 is set

#### Scenario: Acknowledge clears the request
- **WHEN** software writes CR bit 4 after the request
- **THEN** the request is cleared and a later ready condition can request again

#### Scenario: RX interrupt is never requested
- **WHEN** software sets RXIEN with an empty receiver
- **THEN** `I_STAT` bit 8 is not set by the receiver
