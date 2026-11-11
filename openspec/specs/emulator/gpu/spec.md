# emulator/gpu Specification

## Purpose

Defines how the emulated PlayStation GPU decodes drawing commands, maintains draw
state, transfers data into VRAM, and rasterizes polygons and rectangles into its
1024x512 15-bit frame buffer.

## Requirements

### Requirement: GP0 drawing commands decode by opcode

The GPU SHALL accept the GP0 polygon (`0x20`-`0x3F`) and rectangle (`0x60`-`0x7F`)
command families, derive each command's parameter count from the full opcode byte,
and consume exactly that many words before accepting the next command.

#### Scenario: Flat triangle
- **WHEN** a flat untextured triangle command is followed by three vertex words
- **THEN** the triangle is drawn after the third vertex word and the next word is treated as a new command

#### Scenario: Gouraud textured quad
- **WHEN** a Gouraud textured quad command is followed by three additional color words, four vertex words, and four texture words
- **THEN** the quad is drawn after the final texture word

#### Scenario: Incomplete command
- **WHEN** a command word is followed by fewer parameter words than the opcode requires
- **THEN** no primitive is drawn and the received words remain buffered as that command's parameters

### Requirement: Draw state applies to subsequent primitives

The GPU SHALL latch draw mode, texture window, drawing area, drawing offset, and
mask-bit settings from their GP0 commands and SHALL apply the current values to
every primitive drawn afterwards.

#### Scenario: Drawing area clips output
- **WHEN** the drawing area is set and a primitive extends beyond it
- **THEN** only pixels inside the drawing area are written

#### Scenario: Drawing offset shifts geometry
- **WHEN** a non-zero drawing offset is set
- **THEN** subsequent primitives are shifted by that offset before clipping

#### Scenario: Draw mode changes take effect
- **WHEN** a draw-mode command changes the semi-transparency mode or texture depth
- **THEN** later primitives use the new setting while earlier pixels remain unchanged

### Requirement: GP1 reset restores draw state

The GPU SHALL restore draw mode, texture window, drawing area, drawing offset, mask
settings, and the pending command buffer to their power-on values when it receives a
GP1 soft reset command.

#### Scenario: Reset clears latched state
- **WHEN** draw state has been changed and a GP1 reset command is received
- **THEN** primitives drawn after the reset use the power-on drawing values

#### Scenario: Reset abandons an incomplete command
- **WHEN** a multi-word command is partially received and a GP1 reset command is received
- **THEN** the partial command is discarded and the next GP0 word starts a new command

### Requirement: Polygons render as filled spans

The GPU SHALL rasterize triangles and quads as filled areas, splitting each quad
into the triangles formed by vertices 1-2-3 and 2-3-4, and SHALL interpolate vertex
colors and texture coordinates linearly in screen space.

#### Scenario: Triangle fill rule
- **WHEN** a polygon covers a pixel center
- **THEN** that pixel is written, and a pixel whose center lies on the excluded lower-right boundary is not

#### Scenario: Quad diagonal
- **WHEN** a quad is drawn
- **THEN** the shared diagonal is filled exactly once and no gap appears between the two triangles

#### Scenario: Affine interpolation
- **WHEN** a Gouraud-shaded or textured polygon spans the screen
- **THEN** its colors and texture coordinates change linearly across each scanline

#### Scenario: Edge length rejection
- **WHEN** a polygon edge exceeds the documented 1023-pixel horizontal or 511-pixel vertical limit
- **THEN** the polygon is not drawn

### Requirement: Rectangles render as axis-aligned spans

The GPU SHALL draw rectangles as axis-aligned spans and SHALL support variable,
1x1, 8x8, and 16x16 sizes with width and height masked to their documented field
widths.

#### Scenario: Masked zero size draws nothing
- **WHEN** a variable rectangle's raw width or height masks to zero
- **THEN** no pixels are written

#### Scenario: Fixed sprite sizes
- **WHEN** an 8x8 or 16x16 rectangle command is received
- **THEN** a rectangle of that exact size is drawn at the vertex position

### Requirement: Textured primitives sample VRAM

The GPU SHALL sample 4-bit, 8-bit, and 15-bit texture pages from VRAM, resolve
4-bit and 8-bit texels through the CLUT carried by the primitive, apply the texture
window, and skip texels whose color value is zero.

#### Scenario: CLUT lookup
- **WHEN** a 4-bit or 8-bit textured primitive is drawn
- **THEN** each texel index selects a 15-bit color from the primitive's CLUT position

#### Scenario: Zero texel is transparent
- **WHEN** a sampled texel is zero
- **THEN** the destination pixel is left unchanged

#### Scenario: Texture window wraps coordinates
- **WHEN** interpolated texture coordinates fall outside the texture window
- **THEN** they are wrapped within the window before sampling

### Requirement: Textured color and dithering follow GPU rules

The GPU SHALL apply modulation as `(texel * vertex_color) / 128` with per-channel
saturation and SHALL apply the documented 4x4 dither matrix only to Gouraud-shaded
or modulated polygons.

#### Scenario: Neutral modulation
- **WHEN** a modulated primitive uses vertex color `0x808080`
- **THEN** the sampled texel color is unchanged except for 5-bit quantization

#### Scenario: Modulation saturation
- **WHEN** modulation produces a channel value above 255
- **THEN** the channel is clamped to its maximum instead of wrapping

#### Scenario: Rectangles do not dither
- **WHEN** dithering is enabled and a rectangle is drawn
- **THEN** its pixels are quantized without a dither offset

### Requirement: Semi-transparency blends with the destination

The GPU SHALL implement the four semi-transparency modes against the destination
pixel in VRAM with saturating channel arithmetic, and SHALL apply blending to a
textured pixel only when that texel's semi-transparency flag is set.

#### Scenario: All four modes
- **WHEN** a semi-transparent primitive is drawn over an existing pixel
- **THEN** the result matches the selected mode: `B/2+F/2`, `B+F`, `B-F`, or `B+F/4`

#### Scenario: Non-semi texel writes as-is
- **WHEN** semi-transparency is enabled but the sampled texel's flag is clear
- **THEN** the texel color is written without blending

#### Scenario: Saturation
- **WHEN** a blend produces a channel above its maximum or below zero
- **THEN** the channel is clamped instead of wrapping

### Requirement: Mask bit protects and marks pixels

The GPU SHALL set bit 15 on written pixels when set-mask-while-drawing is enabled,
and SHALL skip a write when check-mask-before-drawing is enabled and the destination
pixel already has bit 15 set.

#### Scenario: Check mask skips writes
- **WHEN** check-mask is enabled and a primitive covers a pixel whose bit 15 is set
- **THEN** that pixel is not modified

#### Scenario: Set mask marks writes
- **WHEN** set-mask is enabled
- **THEN** pixels written by primitives and copy transfers have bit 15 set

#### Scenario: Fill ignores the mask
- **WHEN** a fill command runs with mask settings enabled
- **THEN** the fill writes normally and neither checks nor sets bit 15

### Requirement: VRAM transfer commands move pixels

The GPU SHALL implement fill (`0x02`), VRAM-to-VRAM copy (`0x80`), and CPU-to-VRAM
upload (`0xA0`), including documented size masking and per-axis wrapping at the VRAM
edges.

#### Scenario: Fill aligns and masks its rectangle
- **WHEN** a fill command carries unaligned or oversized coordinates
- **THEN** the position and size are masked and aligned as documented, and a masked size of zero draws nothing

#### Scenario: CPU upload writes halfword pairs
- **WHEN** a CPU-to-VRAM upload provides a word per pixel pair
- **THEN** both halfwords are written to successive VRAM positions in the destination rectangle

#### Scenario: Transfer wraps at the edge
- **WHEN** a transfer extends past the right or bottom VRAM edge
- **THEN** it wraps within that axis without carrying into the other axis

#### Scenario: Copy size zero means maximum
- **WHEN** a copy command's raw width or height is zero
- **THEN** the maximum size for that axis is used

### Requirement: GPU status reads report ready state

The GPU SHALL return the documented reset value from its status register, and the
command-receive and DMA-ready bits SHALL read as asserted while the GPU is idle.

#### Scenario: GPUSTAT after reset
- **WHEN** the status register is read after reset
- **THEN** the documented reset value is returned with the command-receive and DMA-ready bits asserted
