# Spec Delta

## ADDED Requirements

### Requirement: Display area follows GP1 state

The GPU SHALL derive the active display rectangle from the `GP1(05)` start,
the `GP1(06)`/`GP1(08)` horizontal range and resolution, and the `GP1(07)`
vertical range.

#### Scenario: BIOS boot display
- **WHEN** the start is `(0, 241)`, the horizontal range is `X1=608`/`X2=3168` in 640-pixel mode, and the vertical range is `Y1=16`/`Y2=255`
- **THEN** the active display rectangle is 640x239 at VRAM `(0, 241)`

#### Scenario: 320-pixel mode
- **WHEN** the horizontal resolution is 320 pixels and the range spans 320 pixels
- **THEN** the derived width is 320

### Requirement: 15bpp display pixels map to RGB555

Each 15bpp display pixel SHALL map its low 15 bits to 5-bit red, green, and
blue channels, with bit 15 not contributing to color.

#### Scenario: Display color mapping
- **WHEN** a VRAM halfword is displayed in 15bpp mode
- **THEN** bits 0-4 select red, bits 5-9 green, and bits 10-14 blue

### Requirement: Display scanout wraps at VRAM edges

Display coordinates SHALL wrap within the 1024x512 VRAM without carrying from
the X axis into the Y axis or from Y into X.

#### Scenario: Display start near the right edge
- **WHEN** the display start plus the visible width passes VRAM X=1023
- **THEN** the next pixel comes from X=0 on the same row

#### Scenario: Display start near the bottom edge
- **WHEN** the display area extends past VRAM Y=511
- **THEN** the next row comes from Y=0 with the same X wrapping

### Requirement: Display disable outputs black

When the display is disabled through GP1(03), the visible display output SHALL
be black rather than the contents of VRAM.

#### Scenario: Display off
- **WHEN** the display is disabled
- **THEN** the presented display image is black
