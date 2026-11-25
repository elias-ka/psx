# Spec Delta

## ADDED Requirements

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
