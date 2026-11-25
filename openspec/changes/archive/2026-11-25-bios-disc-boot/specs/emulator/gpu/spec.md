# Spec Delta

## REMOVED Requirements

### Requirement: Out-of-range Y2 suppresses VBlank IRQ0

**Reason**: Software that programs an out-of-field `Y2` still needs the
field-boundary IRQ0 to advance its VSync counter. Suppressing the interrupt
leaves the guest without a field clock.

**Migration**: The GPU now requests IRQ0 once per field at the field end when
`Y2` is out of range. Use the `GPUSTAT` bit-31 behavior for the active scanline.

## ADDED Requirements

### Requirement: Out-of-range Y2 still requests the field-boundary IRQ0

The GPU SHALL request IRQ0 once per field when `Y2` is outside the current field
length, treating the field end as the VBlank start. The request SHALL occur once
per field and SHALL NOT repeat within the same field.

#### Scenario: Y2 past the last scanline

- **WHEN** `Y2` is greater than or equal to the current field length and the scanline reaches the field end
- **THEN** one VBlank request is generated for that field

#### Scenario: No repeat within the field

- **WHEN** `Y2` is out of range and the scanline remains in the wrapped VBlank window
- **THEN** no further VBlank request is generated for that field

## MODIFIED Requirements

### Requirement: Frontend presents on frame boundaries

The frontend SHALL present one frame per frame boundary and SHALL NOT wait for
a VBlank request to present. An out-of-range `Y2` SHALL NOT stop the frontend
from presenting the current VRAM contents.

#### Scenario: Out-of-range Y2 still presents

- **WHEN** `Y2` is outside the field length and the scanline wraps
- **THEN** the frontend presents the current display frame

#### Scenario: VBlank suppression is independent

- **WHEN** `Y2` is outside the field length
- **THEN** IRQ0 is still requested while frames continue to present

### Requirement: GPUSTAT bit 31 follows the scanline field state

The GPU SHALL report GPUSTAT bit 31 from the active scanline: alternating per
scanline across the visible picture in 240p, independent of the `Y1`..`Y2`
display window, and set only during the long field's displayed lines in 480i.
It SHALL read zero after the visible picture lines.

#### Scenario: 240p field bit

- **WHEN** consecutive scanlines are scanned in 240p
- **THEN** GPUSTAT bit 31 alternates between zero and one

#### Scenario: 240p VBlank bit

- **WHEN** the scanline is past the visible picture lines in 240p
- **THEN** GPUSTAT bit 31 reads zero

#### Scenario: Out-of-field display area

- **WHEN** `Y2` is outside the field length or the software display window
- **THEN** GPUSTAT bit 31 still alternates with the scanline across the visible picture

#### Scenario: 480i long and short fields

- **WHEN** the long field is in its displayed lines and the short field is active
- **THEN** bit 31 reads one in the long field's display and zero in the short field
