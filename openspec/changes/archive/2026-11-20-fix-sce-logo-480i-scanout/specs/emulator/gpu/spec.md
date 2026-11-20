# Spec Delta

## ADDED Requirements

### Requirement: 480i scanout doubles the display height

When `GP1(0x08)` enables vertical interlace, the GPU SHALL derive the active
display area from twice the `GP1(0x07)` line count, starting at the `GP1(0x05)`
vertical coordinate. When interlace is disabled, the line count SHALL remain
`Y2 - Y1`. Both color depths SHALL scan the same doubled row count.

#### Scenario: Interlaced display area doubles

- **WHEN** `GP1(0x07)` selects `Y1=16`/`Y2=256` and `GP1(0x08)` enables vertical interlace
- **THEN** the active display area is 480 lines tall instead of 240

#### Scenario: Non-interlaced display area is unchanged

- **WHEN** `GP1(0x07)` selects `Y1=16`/`Y2=256` and vertical interlace is disabled
- **THEN** the active display area is 240 lines tall

#### Scenario: Doubled area wraps at the VRAM bottom

- **WHEN** a 480-line interlaced area starts at VRAM row 400
- **THEN** scanout reads rows 400 through 511 and then rows 0 through 367

#### Scenario: 24bpp interlaced scanout doubles rows

- **WHEN** 24bpp display is selected with vertical interlace enabled
- **THEN** the scanout covers the doubled row count with three VRAM bytes per pixel

### Requirement: Interlaced scanout presents the full frame

The GPU SHALL scan the full doubled display rectangle from the display start, so
a presented interlaced frame contains all 480 lines of the frame rather than one
field's 240 lines. The field that was not drawn most recently SHALL still be
read from VRAM.

#### Scenario: Static interlaced image is complete

- **WHEN** an interlaced image has content in rows 240 through 479 of its frame
- **THEN** the presented frame includes those rows instead of ending at row 239

#### Scenario: Alternating fields combine

- **WHEN** consecutive fields draw different rows of one interlaced frame
- **THEN** the presented frame shows the rows from both fields
