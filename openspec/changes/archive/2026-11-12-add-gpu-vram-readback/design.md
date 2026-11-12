# Design

## Context

See `proposal.md` - Why for the BIOS wait this change addresses.

The GPU's command decoder already recognizes `GP0(0xC0)` as a three-word
command: `gp0_start` sets `gp0_param_needed = 2` for opcode code 6, and
`gp0_finalize` currently has a no-op `case 6` marked "VRAM-to-CPU readback is
deferred." `gpu_read` returns status for GP1 offsets 4/6 and returns zero for
the GP0 read port.

At the BIOS wait, the GPU holds `0xC0000000`, source `(704, 468)`, and size
`16x1`, while GPUSTAT bit 27 is clear. The shell is polling that bit.

## Goals / Non-Goals

**Goals:**

- Serve `GP0(0xC0)` reads from VRAM with the documented halfword ordering.
- Set and clear RFFL so the CPU can pace the transfer.
- Make the BIOS 16x1 read complete and let the shell advance.
- Keep the read state inside the machine-owned `Gpu` struct with no allocation.

**Non-Goals:**

- Display scanout and frontend cropping.
- 24bpp reads, 2MB VRAM, and 16-bit GPUREAD accesses.
- GPU FIFO/busy timing for ordinary commands.
- DMA readback acceptance criteria. DMA2 direction 0 already reads GP0; it will
  use the same path but is not required for this change.

## Decisions

### Read state lives in `Gpu`

Add fixed fields:

```text
bool read_active;
u32 read_x;
u32 read_y;
u32 read_w;
u32 read_h;
u32 read_index;   // halfword index
```

`gpu_clear_state` already zeroes the struct, so a reset discards the read.
`begin_read` populates the fields from the command parameters, and `gpu_read`
advances `read_index` as data is consumed. No arena allocation is involved.

### GP0(0xC0) uses the existing command path

`gp0_start` already consumes two parameters for code 6. Add a `begin_read`
case in `gp0_finalize`:

```text
x = source & 0x3FF
y = (source >> 16) & 0x1FF
w = ((raw_w - 1) & 0x3FF) + 1
h = ((raw_h - 1) & 0x1FF) + 1
```

This matches the copy/upload size decoding. The transfer is always 15-bit
VRAM halfwords; 24bpp reads are out of scope.

### GPUREAD composes two halfwords per word

`gpu_read` at GP0 offset 0 returns:

```text
word = pixel(read_index) | (pixel(read_index + 1) << 16)
read_index += 2
```

`pixel(i)` uses row-major coordinates:

```text
x = (read_x + (i % read_w)) & 0x3FF
y = (read_y + (i / read_w)) & 0x1FF
```

The masking wraps each axis independently. For an odd pixel count, the final
word's high halfword is a padding value; this change uses zero. The 1x1
JaCzekanski `vramGet` helper and the BIOS 16x1 read do not depend on a different
padding value.

Alternative considered: storing the whole region in a temporary FIFO. VRAM is
already available and the read is consumed in order, so computing each halfword
on demand avoids a buffer and extra copies.

### RFFL and IDLE are status bits

`begin_read` sets GPUSTAT bit 27 and clears bit 26. After the last halfword is
consumed, `gpu_read` clears bit 27 and sets bit 26. Other status bits are left
untouched. The read is served synchronously; the GPU does not model transfer
latency or a FIFO depth.

`GP1(00)` calls `gpu_clear_state`, which clears the read fields and the status
reset value. `GP1(01)` clears the read fields and RFFL/IDLE as well, so a
command-buffer reset abandons a pending transfer.

### DMA direction 0 uses the same GPUREAD path

`dma_run_gpu_block` already reads `0x1F801810` for the device-to-RAM direction.
With `gpu_read` implemented, those words come from the FIFO. No DMA code change
is required for the BIOS read, which uses CPU GPUREAD accesses.

## Risks / Trade-offs

- **Padding halfword value** -> This change returns zero for an odd final
  halfword. The documentation only says an extra halfword is added; if a test
  ROM expects the next VRAM halfword, adjust this later.
- **16-bit GPUREAD reads are not modeled** -> The BIOS and JaCzekanski helpers
  use 32-bit reads. A 16-bit read will not advance the FIFO in this change.
- **Synchronous read timing** -> RFFL is available immediately after the
  command parameters, and each read returns data without FIFO/busy delay.
  Software that measures GPU read latency will see idealized timing.
- **DMA read path is incidental** -> It should work through the same port, but
  it is not part of this change's acceptance criteria.
- **24bpp/2MB VRAM** -> Reads are 15-bit and 1MB only.

## Migration Plan

No external data or saved state changes. The change is internal to `Gpu` and
ships with the normal `psx2` build. Rollback is a revert of the read fields,
`begin_read`, `gpu_read`, and the GPU spec delta.

## Open Questions

- Whether the odd-halfword padding is zero or the next VRAM halfword can be
  checked later with a focused test ROM or hardware trace.
- 16-bit GPUREAD semantics can be added when a consumer needs them.
- After the readback completes, the BIOS waits in a GPU queue/status loop at
  `0x80050E48` instead of the old RFFL loop. That is a separate GPU
  queue/DMA-completion dependency, not a readback failure, and belongs to a
  follow-up timing change.
