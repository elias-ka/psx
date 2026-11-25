# Spec Delta

## ADDED Requirements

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
