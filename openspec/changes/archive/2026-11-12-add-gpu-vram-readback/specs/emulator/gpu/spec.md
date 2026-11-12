# Spec Delta

## ADDED Requirements

### Requirement: GP0 VRAM-to-CPU read starts a transfer

The GPU SHALL decode `GP0(0xC0)` with a source coordinate and width/height
parameters, apply the documented copy-size masking, and prepare a read transfer
for the requested VRAM region.

#### Scenario: Sixteen-pixel read
- **WHEN** software sends `GP0(0xC0)` with source `(704, 468)` and size `16x1`
- **THEN** the GPU prepares 16 halfwords from that VRAM row for GPUREAD

#### Scenario: Zero size means maximum
- **WHEN** a read command supplies zero for a width or height field
- **THEN** that axis uses its documented maximum size

### Requirement: GPUREAD returns two halfwords per word

A 32-bit GPUREAD SHALL return the first VRAM halfword in bits 0-15 and the
second in bits 16-31, scanning the requested region in row-major order.

#### Scenario: Two pixels in one word
- **WHEN** a 2x1 read of VRAM pixels `A` then `B` is performed
- **THEN** the first 32-bit GPUREAD returns `A | (B << 16)`

#### Scenario: Odd pixel count
- **WHEN** a read covers an odd number of pixels
- **THEN** the final 32-bit word contains the last pixel in bits 0-15 and a padding halfword in bits 16-31

### Requirement: VRAM reads wrap at the edges

A read transfer SHALL wrap its source coordinates within the 1024x512 VRAM
without carrying from the X axis into the Y axis or from Y into X.

#### Scenario: Read past the right edge
- **WHEN** a read row extends past VRAM X=1023
- **THEN** the next halfword comes from X=0 on the same row

#### Scenario: Read past the bottom edge
- **WHEN** a read extends past VRAM Y=511
- **THEN** the next row comes from Y=0 without changing the X wrap behavior

### Requirement: RFFL tracks readback availability

The GPU SHALL set GPUSTAT bit 27 (RFFL) after accepting the `0xC0` parameters
and SHALL keep it set until all requested data words have been read. It SHALL
clear RFFL and restore GPUSTAT bit 26 (IDLE) after the final word.

#### Scenario: RFFL after command parameters
- **WHEN** the GPU accepts the `0xC0` source and size parameters
- **THEN** GPUSTAT bit 27 reads one and bit 26 reads zero

#### Scenario: RFFL clears after the last word
- **WHEN** the CPU reads the final data word
- **THEN** GPUSTAT bit 27 clears and bit 26 reads one

### Requirement: Reset aborts a pending read

A GP1 soft reset or command-buffer reset SHALL abandon any pending VRAM read,
clear RFFL, and restore the GPU to the idle command state.

#### Scenario: Reset during readback
- **WHEN** GP1(00) or GP1(01) is written while a read transfer is pending
- **THEN** the pending data is discarded, RFFL clears, and the next GP0 word starts a new command
