# Spec Delta

## ADDED Requirements

### Requirement: Display color depth follows GP1(08) bit 4

The GPU SHALL convert display pixels with the color depth selected by
`GP1(0x08)` bit 4: RGB555 for 15bpp and three VRAM bytes for 24bpp. A 24bpp
display SHALL present its pixel data instead of black.

#### Scenario: 24bpp display is not black
- **WHEN** `GP1(0x08)` selects 24bpp and the display is enabled
- **THEN** the presented pixels come from the 24bpp VRAM stream rather than black

#### Scenario: Color depth change applies to scanout
- **WHEN** `GP1(0x08)` changes the color depth
- **THEN** subsequent presentation uses the newly selected depth

#### Scenario: 15bpp remains RGB555
- **WHEN** `GP1(0x08)` selects 15bpp
- **THEN** pixels are still decoded as RGB555 with bit 15 ignored

### Requirement: 24bpp display pixels read three VRAM bytes

In 24bpp mode the GPU SHALL read three consecutive VRAM bytes per pixel in
red, green, blue order, with two pixels per three halfwords starting at the
display start halfword. The halfword index SHALL wrap at the VRAM row edge.

#### Scenario: First pixel at the display start
- **WHEN** a 24bpp display starts at halfword `N`
- **THEN** red is the low byte of halfword `N`, green its high byte, and blue the low byte of halfword `N+1`

#### Scenario: Second pixel shares halfwords
- **WHEN** the second 24bpp pixel is decoded
- **THEN** red is the high byte of halfword `N+1`, green the low byte of halfword `N+2`, and blue its high byte

#### Scenario: Pixel offset from the display start
- **WHEN** 24bpp pixel `p` is decoded
- **THEN** its first byte is at byte offset `3*p` from the start of the display start halfword

#### Scenario: Pixel at the VRAM row edge
- **WHEN** a 24bpp pixel needs bytes from the halfword after VRAM X=1023
- **THEN** the remaining bytes come from halfword X=0 on the same row
