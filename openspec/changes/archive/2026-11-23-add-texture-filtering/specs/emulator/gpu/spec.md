# Spec Delta

## ADDED Requirements

### Requirement: Texture filtering is selectable

The GPU SHALL support two texture sampling modes: `nearest`, which reads the texel
containing the sample point, and `bilinear`, which blends the four texels around it
by the fractional part of the coordinate. The default SHALL be `nearest` so
hardware-accurate output remains the baseline.

#### Scenario: Nearest sampling

- **WHEN** the filter mode is `nearest`
- **THEN** each pixel takes the colour of the single texel containing its texture coordinate

#### Scenario: Bilinear sampling

- **WHEN** the filter mode is `bilinear` and the sample point falls between texels
- **THEN** the pixel is the weighted average of the four surrounding texels, with the weights taken from the fractional part of the coordinate

#### Scenario: Bilinear across a transparent texel

- **WHEN** the filter mode is `bilinear` and the texel containing the sample point is zero
- **THEN** the pixel is left unwritten, as in nearest sampling, so transparent texels do not bleed into their neighbours

#### Scenario: Clut and page lookup under filtering

- **WHEN** the filter mode is `bilinear`
- **THEN** each of the four texels is resolved through the primitive's CLUT and texture page before blending

### Requirement: Filter selection is a presentation choice

The emulator SHALL keep the filter mode out of the emulated GPU state and SHALL
leave the test harness on `nearest`, so reference comparisons and the golden-image
suite are unaffected by the setting.

#### Scenario: Harness stays exact

- **WHEN** the GPU golden-image tests run
- **THEN** they sample with `nearest` regardless of the emulator's configured mode

#### Scenario: Mode survives a GPU reset

- **WHEN** the game resets the GPU
- **THEN** the configured filter mode is unchanged
