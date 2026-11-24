# Design

## Context

See `proposal.md` for motivation. Current state that shapes the approach:

- The bus has no MDEC region; `1F801820h` and `1F801824h` fall through to the
  generic I/O block and read zero.
- DMA has explicit paths for GPU, CD-ROM, SPU, and OTC; channels 0 and 1 have
  registers but no transfer implementation.
- The DMA engine moves a whole channel eagerly when CHCR starts, then completes
  the channel after a delay proportional to the word count. There is no
  per-word request pin to wait on.
- The decode algorithm is fully specified in
  `ps1_docs/cpu/mdec/macroblockdecodermdec.md`, including the RLE block format,
  the real and fast IDCT, the standard scale matrix, and YUV-to-RGB.

## Goals / Non-Goals

**Goals:**

- SotN's and similar FMV intros decode into visible frames.
- Commands 1, 2, and 3 work from both CPU writes and DMA0.
- Decoded output is readable by CPU and DMA1 in the layout games expect.
- Fixed register, status, and reset behavior is testable without a game.

**Non-Goals:**

- 4bpp and 8bpp monochrome/texture decoding.
- Bit-exact IDCT or YUV rounding, MDEC cycle timing, or exact FIFO depths.
- Streaming output in the middle of a command's parameter stream.
- CD audio and the rest of the FMV pipeline.

## Decisions

### Buffer the command's parameters, then decode

The command word carries the parameter count. The device appends parameter
words to an arena-owned buffer and starts decoding when the count is reached.
This matches the eager DMA model and the usual game pattern of sending a strip
or a frame per command.

Alternative considered: a streaming decoder that produces blocks as words
arrive. It would need a 32-word input FIFO and output back-pressure, and games
would see DREQ0/DREQ1 change mid-command. The extra machinery buys nothing
visible for the way PS1 games use the device. The risk is a game that waits for
output before finishing a command's parameters; that pattern is noted in the
risks rather than designed for.

### Real IDCT with the uploaded scale table

Use the documented matrix multiply twice (columns then rows) with the uploaded
scale matrix. It is 1024 multiplies per block, which is affordable at 320x240
and 15 fps, and it respects a game that uploads a non-standard matrix. The
fast path in the documentation assumes the standard matrix and adds a second
approximation to reason about.

The transform runs in integer math with a rounding step after each pass, close
to the documented low-level version. Pixel-exact IDCT is not a goal.

### Compose 16x16 macroblocks on the host

The MDEC emits 8x8 blocks and the real DMA1 reorders them into 16x16
macroblocks. Because the emulator's DMA1 simply copies words, the device
composes the final 16x16 raster image itself: Cr, Cb, and Y1 through Y4 go
through YUV-to-RGB into a 16x16 buffer, then into the output stream. Manual
response-port readers therefore see the composed stream rather than the
hardware's per-block order; video paths use DMA1 and get the composed result.

### Output buffer sized for a full frame

The machine owns a 256 KiB input buffer (65536 parameter words) and a 1 MiB
output buffer, enough for a 640x480 24bpp frame. Only the used prefix is
visible. Buffers live in the persistent arena; the device never allocates.

### Reset keeps the tables

Reset aborts the command, empties the ports, and sets status to `80040000h`,
but leaves the quant and scale tables. The documentation says games upload the
tables once, not after every reset.

### DMA completes eagerly with a word-count delay

MDECin reads the parameter words from RAM and feeds the command port; MDECout
reads the response words and writes them to RAM. Both use the existing
`dma_finish_channel` delay so the completion interrupt does not arrive on the
same instruction that starts the transfer.

## Data Layout and Lifetime

- `Mdec` is a field on `Machine`, initialized in `machine_create` and reset in
  `machine_reset`.
- `u16 quant_y[64]`, `u16 quant_uv[64]`, `s16 scale[64]` persist across reset.
- `u32* input` (65536 words) and `u8* output` (1 MiB) are pushed from the
  persistent arena at creation.
- `input_words`, `output_bytes`, `output_read` track the current command.
- No per-command allocation; no exceptions or RTTI.

## Timing and Accuracy

- Decode is synchronous with the last parameter word. Games see ready status
  immediately after the parameter count is satisfied.
- Status FIFO bits are approximated: input is never reported full, and output
  is reported non-empty until the last word is read.
- The fixed-point IDCT and YUV conversion follow the documented constants but
  are not bit-exact; block seams from rounding are accepted.
- MDEC cycle cost is not modelled. It is a device read/write cost only.

## Risks / Trade-offs

- **A game waits for output before sending all parameters of one command.** →
  Out of scope; games that need it would stall. Detect with a real game before
  widening the design.
- **Manual port reads expect the 8x8 block order.** → Video paths use DMA1 and
  get the composed order; document the limitation.
- **Large or malformed parameter counts.** → Clamp to the input buffer and stop
  decoding at the buffer end rather than overrun.
- **Output larger than 1 MiB.** → Stop at the buffer end and expose what was
  decoded; no game at 320x240 comes close.
- **Games using mono modes for textures.** → Out of scope; they will show
  missing or corrupt textures until a follow-up adds 4/8bpp.

## Migration Plan

1. Add the device skeleton, registers, status, and reset with tests.
2. Add tables and the colored decode with a flat-macroblock test.
3. Add DMA0 and DMA1 with transfer tests.
4. Wire the device into the bus and run SotN's intro.
5. Run the full suite and the WAV hash check; rollback is one commit.

## Open Questions

None that change the approach.
