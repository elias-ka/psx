# Spec Delta

## ADDED Requirements

### Requirement: Field wrap marks a frame boundary

The GPU SHALL mark one frame boundary each time the scanline wraps from the
last line of a field to line 0. Marking SHALL depend only on the field clock,
not on VBlank or IRQ0.

#### Scenario: Normal NTSC field
- **WHEN** the field is 263 lines and the scanline wraps from line 262 to line 0
- **THEN** exactly one frame boundary is marked

#### Scenario: Y2 past the field length
- **WHEN** `Y2` is greater than or equal to the field length
- **THEN** a frame boundary is still marked at each field wrap

#### Scenario: Equal Y1 and Y2
- **WHEN** `Y1` equals `Y2`
- **THEN** a frame boundary is still marked at each field wrap

### Requirement: Frontend presents on frame boundaries

The frontend SHALL present one frame per frame boundary and SHALL NOT wait for
a VBlank request to present. A suppressed VBlank SHALL leave the window
responsive and displaying the current VRAM contents.

#### Scenario: Out-of-range Y2 still presents
- **WHEN** `Y2` is outside the field length and the scanline wraps
- **THEN** the frontend presents the current display frame

#### Scenario: VBlank suppression is independent
- **WHEN** `Y2` is outside the field length
- **THEN** no IRQ0 is requested while frames continue to present
