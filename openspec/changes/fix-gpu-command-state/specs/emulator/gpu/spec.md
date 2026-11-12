# Spec Delta

## ADDED Requirements

### Requirement: GPU info commands expose draw state

The GPU SHALL latch the requested value when `GP1(0x10)` is written and SHALL
return it on the next GPUREAD when no VRAM readback is active.

#### Scenario: Read draw area top-left
- **WHEN** `GP1(0x10)` subcommand `0x03` is written after the draw area top-left was set
- **THEN** GPUREAD returns the current left and top coordinates

#### Scenario: Read draw area bottom-right
- **WHEN** `GP1(0x10)` subcommand `0x04` is written
- **THEN** GPUREAD returns the current right and bottom coordinates

#### Scenario: Read drawing offset
- **WHEN** `GP1(0x10)` subcommand `0x05` is written
- **THEN** GPUREAD returns the current X and Y drawing offsets

#### Scenario: Read texture window
- **WHEN** `GP1(0x10)` subcommand `0x02` is written
- **THEN** GPUREAD returns the current texture-window register

#### Scenario: Read GPU version
- **WHEN** `GP1(0x10)` subcommand `0x07` is written
- **THEN** GPUREAD returns the emulated GPU version

#### Scenario: Unsupported info subcommand
- **WHEN** `GP1(0x10)` is written with a subcommand that returns nothing
- **THEN** GPUREAD retains its previous latched value

### Requirement: GP0 interrupt request raises IRQ1

The GPU SHALL set GPUSTAT bit 24 and request interrupt source 1 when it receives
GP0 `0x1F`, and `GP1(0x02)` SHALL clear bit 24 and the request.

#### Scenario: Interrupt request
- **WHEN** GP0 `0x1F` is received
- **THEN** GPUSTAT bit 24 reads one and interrupt source 1 is requested

#### Scenario: Interrupt acknowledge
- **WHEN** `GP1(0x02)` is received while the request is active
- **THEN** GPUSTAT bit 24 clears and source 1 is no longer requested

### Requirement: Drawing area bounds are inclusive

The GPU SHALL treat the drawing area's right and bottom coordinates as inclusive
and SHALL clamp the resulting bounds to the VRAM dimensions.

#### Scenario: Pixel on the right edge
- **WHEN** a primitive covers X equal to the drawing area's right coordinate
- **THEN** that pixel is written

#### Scenario: Pixel on the bottom edge
- **WHEN** a primitive covers Y equal to the drawing area's bottom coordinate
- **THEN** that pixel is written

#### Scenario: Inverted drawing area
- **WHEN** the left coordinate exceeds the right coordinate or the top exceeds the bottom
- **THEN** no pixels are written

### Requirement: GPUSTAT mirrors display control

The GPU SHALL reflect `GP1(0x03)` in GPUSTAT bit 23 and `GP1(0x08)` in GPUSTAT
bits 17-22, preserving all other status bits.

#### Scenario: Display disable bit
- **WHEN** `GP1(0x03)` disables the display
- **THEN** GPUSTAT bit 23 reads one

#### Scenario: Display mode bits
- **WHEN** `GP1(0x08)` selects a resolution, video mode, color depth, or interlace setting
- **THEN** the corresponding GPUSTAT bits report the selected mode

#### Scenario: Other status bits survive
- **WHEN** the display control registers change
- **THEN** the DMA, ready, interrupt, and field bits keep their values

### Requirement: GP1(0x09) leaves the 1MB VRAM model unchanged

The GPU SHALL accept `GP1(0x09)` and latch its upper-VRAM enable bit without
changing the emulated 1MB VRAM size or addressing.

#### Scenario: Upper-VRAM enable is accepted
- **WHEN** `GP1(0x09)` is written with bit 0 set
- **THEN** the command is accepted and VRAM accesses still wrap within 1MB

### Requirement: Polylines render segments

The GPU SHALL draw each pair of polyline vertices as a line segment, supporting
flat and Gouraud shading, applying the drawing offset and inclusive drawing-area
clip, and terminating on the documented `0x50005000` word.

#### Scenario: Flat polyline
- **WHEN** a flat polyline command is followed by two or more vertex words and a terminator
- **THEN** a line is drawn between each consecutive pair of vertices

#### Scenario: Gouraud polyline
- **WHEN** a Gouraud polyline command is followed by alternating color and vertex words
- **THEN** each segment interpolates its endpoint colors

#### Scenario: Polyline terminator
- **WHEN** the `0x50005000` word is received at a vertex boundary
- **THEN** the polyline ends and the next word is treated as a new command

#### Scenario: Polyline clipping
- **WHEN** a segment extends outside the drawing area
- **THEN** only the pixels inside the area are written
