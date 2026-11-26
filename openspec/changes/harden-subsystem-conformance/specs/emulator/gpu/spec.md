# Spec Delta

## MODIFIED Requirements

### Requirement: GPU status reads report ready state

The GPU SHALL return the documented reset value from its status register. GPUSTAT
bit 26 (IDLE) SHALL report whether the GPU can accept the next command word, bit
28 (WFEP) SHALL report whether the GP0 write FIFO is empty, and bit 25 (DREQ)
SHALL follow the GP1(04) DMA direction. The ready bits SHALL be asserted after
reset and SHALL return to ready after the GPU consumes the last queued command
word.

#### Scenario: GPUSTAT after reset
- **WHEN** the status register is read after reset
- **THEN** the documented reset value is returned with the command-receive and DMA-ready bits asserted

#### Scenario: Queued command completion
- **WHEN** command words are queued and the GPU consumes the last one
- **THEN** IDLE and WFEP report ready again

#### Scenario: DREQ follows DMA direction
- **WHEN** `GP1(04)` selects a DMA direction
- **THEN** GPUSTAT bit 25 reports that direction's documented request state

#### Scenario: Upload waiting for image data
- **WHEN** a `0xA0` upload has consumed its parameters and is waiting for pixel words
- **THEN** IDLE reads zero, WFEP reads one, and DREQ reads one for directions 1 and 2

### Requirement: Semi-transparency blends with the destination

The GPU SHALL implement the four semi-transparency modes against the destination
pixel in VRAM with saturating channel arithmetic, and SHALL apply blending to a
textured pixel only when that texel's semi-transparency flag is set. Polygon,
rectangle, line, and polyline commands SHALL blend when their primitive's
semi-transparency bit is set.

#### Scenario: All four modes
- **WHEN** a semi-transparent primitive is drawn over an existing pixel
- **THEN** the result matches the selected mode: `B/2+F/2`, `B+F`, `B-F`, or `B+F/4`

#### Scenario: Non-semi texel writes as-is
- **WHEN** semi-transparency is enabled but the sampled texel's flag is clear
- **THEN** the texel color is written without blending

#### Scenario: Saturation
- **WHEN** a blend produces a channel above its maximum or below zero
- **THEN** the channel is clamped instead of wrapping

#### Scenario: Semi-transparent line
- **WHEN** a line command with its semi-transparency bit set crosses an existing pixel
- **THEN** the pixel is blended with the selected mode instead of overwritten

## ADDED Requirements

### Requirement: GP1(01) ends a pending CPU-to-VRAM upload

Writing `GP1(01)` SHALL abandon a pending `GP0(0xA0)` upload, discard any
buffered image words, and make the next GP0 word start a new command.

#### Scenario: Upload aborted

- **WHEN** an `0xA0` upload is awaiting more pixel words and software writes `GP1(01)`
- **THEN** the upload ends and the next GP0 word is decoded as a command

#### Scenario: Drawing resumes

- **WHEN** an upload is aborted and software then sends a polygon command
- **THEN** the polygon is drawn normally

### Requirement: Unimplemented GP1 commands are ignored

Only GP1 commands `00h` through `09h`, `10h` through `1Fh`, and the `50h`,
`90h`, and `D0h` aliases of `GP1(10h)` SHALL act. Every other GP1 command byte
SHALL be ignored without changing draw state, display state, or DMA direction.

#### Scenario: No reset from 40h

- **WHEN** software writes `GP1(40h)`
- **THEN** draw state, display state, and DMA direction are unchanged

#### Scenario: No reset from C0h

- **WHEN** software writes `GP1(C0h)`
- **THEN** the GPU does not perform a soft reset

#### Scenario: Info alias still works

- **WHEN** software writes `GP1(50h)` with an info subcommand
- **THEN** GPUREAD returns the requested value as for `GP1(10h)`
