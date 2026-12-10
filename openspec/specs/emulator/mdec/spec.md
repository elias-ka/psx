# emulator/mdec Specification

## Purpose

Defines the PlayStation macroblock decoder: its register window, command and
parameter protocol, the compressed-stream decode that turns run-length blocks
into pixels, and the output a game sends to video memory. ps1_docs/cpu/mdec/
macroblockdecodermdec.md

## Requirements

### Requirement: MDEC registers follow the documented layout

The MDEC SHALL expose a command/parameter word at `1F801820h` for writes and a
data-response word for reads, and a status/control word at `1F801824h`. A reset
write SHALL abort the current command and set the status to `80040000h` without
clearing the quant or scale tables.

#### Scenario: Reset status
- **WHEN** software writes the reset bit to the control register
- **THEN** the status reads `80040000h` and the command in progress is abandoned

#### Scenario: Quant tables survive reset
- **WHEN** software uploads a quant table, resets the MDEC, and starts a decode
- **THEN** the decode still uses the uploaded table

### Requirement: The command port accepts a command and its parameters

A write to the command/parameter port SHALL start a command when no command is
pending and otherwise append a parameter word. The status SHALL report the
parameter words remaining minus one in bits 15 through 0, busy in bit 29, and
the command's output depth, signedness, and 15-bit flag in bits 26 through 23.

#### Scenario: Parameter count
- **WHEN** software writes command 1 with a parameter count of six and then six words
- **THEN** the status reports five remaining words until the last is written and then reports ready

#### Scenario: Output depth is reflected
- **WHEN** software starts a decode with 24bpp output
- **THEN** status bits 26 through 25 report the 24bpp depth

### Requirement: The decode command produces colored macroblocks

Command 1 SHALL decode the parameter stream as colored macroblocks: a Cr block,
a Cb block, and four Y blocks per 16x16 macroblock. Each block SHALL be
run-length decoded, dequantized with the current table, transformed by the
uploaded scale matrix, and combined through YUV-to-RGB into 15bpp or 24bpp
pixels. Bits in the stream may be padded with `FE00h` between blocks. Decoding
SHALL proceed incrementally over guest cycles until busy clears, appending
decoded macroblocks in input order. With the standard scale table the transform
MAY use the fast IDCT, differing from the direct matrix transform by at most two
LSB per channel.

#### Scenario: Flat macroblock
- **WHEN** a macroblock contains only DC values and end-of-block markers
- **THEN** its 16x16 output is a single flat colour with no block seams

#### Scenario: 24bpp output length
- **WHEN** one colored macroblock is decoded at 24bpp
- **THEN** the output is 768 bytes (256 pixels of three bytes)

#### Scenario: 15bpp output length
- **WHEN** one colored macroblock is decoded at 15bpp
- **THEN** the output is 512 bytes (256 pixels of two bytes)

#### Scenario: Padding is ignored
- **WHEN** the stream contains `FE00h` between blocks or after the last macroblock
- **THEN** the decoder skips it rather than treating it as image data

#### Scenario: Busy lasts for the decode duration
- **WHEN** the last parameter word of a decode command is written
- **THEN** the busy bit remains set while macroblocks decode over subsequent guest cycles and clears only when the last macroblock is decoded

#### Scenario: Standard scale table fast path
- **WHEN** the standard scale table is uploaded and a flat macroblock is decoded
- **THEN** the output is the same flat colour as the direct matrix transform produces, within two LSB per channel

#### Scenario: Fast path matches the direct transform on AC content
- **WHEN** a macroblock with AC coefficients is decoded with the standard scale table
- **THEN** every output channel is within two LSB of the direct matrix transform's output

### Requirement: The quant and scale commands configure the decoder

Command 2 SHALL load 64 luminance quant bytes and, when its colour bit is set,
64 colour quant bytes. Command 3 SHALL load 64 signed halfwords as the IDCT
scale matrix.

#### Scenario: Luminance-only quant table
- **WHEN** command 2 has its colour bit clear
- **THEN** only the luminance table changes

#### Scenario: Luminance and colour quant tables
- **WHEN** command 2 has its colour bit set
- **THEN** both tables change

#### Scenario: Scale table replaces the matrix
- **WHEN** command 3 supplies a non-standard scale matrix
- **THEN** subsequent decodes use that matrix

### Requirement: Output is delivered through a readable FIFO

Decoded pixels SHALL be readable from the data-response port as 32-bit words,
and the status SHALL report whether output is available. The data-out request
bit SHALL be set when the control register enables requests and output is
pending. Output SHALL become readable incrementally as macroblocks complete,
before the decode command finishes.

#### Scenario: Output available
- **WHEN** a decode finishes producing pixels
- **THEN** status bit 31 reads not-empty and reading the response port returns the first word

#### Scenario: FIFO drains
- **WHEN** the last output word is read
- **THEN** status bit 31 reads empty

#### Scenario: Output available while busy
- **WHEN** a decode is in progress, at least one macroblock has been decoded, and busy is still set
- **THEN** status bit 31 reads not-empty and the decoded pixels are readable from the data-response port

### Requirement: MDEC-out DMA waits for decoded output

An MDEC-out DMA channel started before the requested output bytes are decoded
SHALL NOT complete, and SHALL NOT deliver zero-filled words for undecoded
output; it SHALL complete only after the needed macroblocks have been decoded,
delivering the decoded pixels in order.

#### Scenario: DMA-out started while busy
- **WHEN** MDEC-out DMA is started for a decode that is still in progress
- **THEN** the channel completes after the requested macroblocks are decoded and the transferred words are the decoded pixels
