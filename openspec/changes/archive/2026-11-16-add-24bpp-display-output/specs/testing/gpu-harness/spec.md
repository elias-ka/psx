# Spec Delta

## ADDED Requirements

### Requirement: Derived display image follows the active color depth

The harness SHALL derive each displayed pixel using the color depth selected by
the GPU's display mode, reading RGB555 for 15bpp and three VRAM bytes for
24bpp.

#### Scenario: 24bpp golden test
- **WHEN** a test selects a 24bpp display and supplies a reference image
- **THEN** the derived image uses the 24bpp byte stream and can match the reference exactly

#### Scenario: 15bpp golden tests are unchanged
- **WHEN** a test selects a 15bpp display
- **THEN** the derived image still uses RGB555 and existing golden results do not change
