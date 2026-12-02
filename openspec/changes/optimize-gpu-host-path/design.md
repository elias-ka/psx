# Design

## Context

See `proposal.md` for motivation and `specs/emulator/gpu/spec.md` for the
behavior change.

The current GPU device code is synchronous: `gpu_write` decodes a GP0 word,
`gp0_finalize` draws immediately, and VRAM transfers write the `u16` shadow one
pixel at a time. The software rasterizer is still the only renderer, so every
optimization in this change must leave nearest-sampled output and the golden
images unchanged.

Relevant hardware pages:

- `ps1_docs/gpu/memory-transfer-commands.md` for upload, fill, copy, and
  readback sizes and wrap behavior.
- `ps1_docs/gpu/rendering-attributes.md` for mask-bit transfer behavior.
- `ps1_docs/gpu/status-register.md` for WFEP, IDLE, DREQ, and RFFL.
- `ps1_docs/gpu/timings.md` for the line and field periods.

## Goals / Non-Goals

**Goals:**

- Remove per-word integer division and per-pixel function calls from uploads,
  fills, copies, and readbacks.
- Remove the per-word GPUSTAT rewrite and the per-primitive draw-state rebuild.
- Give DMA a direct GP0 path that skips bus dispatch and tracing when tracing
  is off.
- Remove the in-VRAM bilinear filter and its host option.
- Add counters and a benchmark so the CPU cost of the GPU device path can be
  measured before the renderer changes it.

**Non-Goals:**

- The SDL_GPU renderer, shader toolchain, output filters, MSAA, and GPU
  presentation.
- A command FIFO, asynchronous GPU command execution, or changed command
  timing.
- Changing software rasterization rules or golden-image tolerances.

## Decisions

### D1. Cursor state instead of index division

`copy_word` currently derives the destination with `copy_index % copy_w` and
`copy_index / copy_w`; `read_halfword` derives the read position the same way.
Both become explicit cursors:

```
copy_cx, copy_cy      current upload destination within the transfer
copy_remaining        pixels left in the transfer
read_cx, read_cy      current readback position
read_remaining        halfwords left in the readback
```

The odd-width upload hold remains: a word whose high halfword belongs to the
next row is held until the following word, and `GP1(01)` flushes it. The cursor
makes the hold a plain comparison (`cx == copy_w`) rather than a second modulo.

`ps1_docs/gpu/memory-transfer-commands.md` pins the row-major order and the
size masking; the cursor advances in that order and wraps per axis exactly as
the current code does.

### D2. Row writers, not per-pixel calls

Upload, fill, and copy each move from a per-pixel helper call to a row writer:

- **Upload**: when mask check is off and no pixel tags are being written, the
  two halfwords of a word are stored as one `u32` when they are adjacent and
  stay in the same row. Row ends and the held halfword fall back to `u16`
  stores. When mask check or set is enabled, a masked writer handles the row.
- **Fill**: the row is split at the VRAM edge, then filled with 32- or 64-bit
  stores. The DFE/interlace row skip is evaluated once per row, not per pixel.
- **Copy**: a disjoint, unmasked, untagged copy uses `mem_copy` per row segment.
  Overlapping or masked copies keep the ordered per-pixel loop, because
  `ps1_docs/gpu/memory-transfer-commands.md` defines a forward row-major copy
  and an optimized `memmove`-style path would change the observable result.
- **Readback**: a row pointer is advanced per halfword; no division.

Pixel tags stay a separate writer dimension. The loops specialize on
`pixel_tags == nullptr` so the normal path has no tag branch.

A future GPU upload backend can reuse the row-writer boundary to stage a row
into a transfer buffer. No staging allocation is added in this change, because
the destination is still the CPU `vram` shadow.

### D3. Direct GP0 path for DMA

Add `gpu_gp0_write(Gpu*, u32 word)` for the DMA layer. When neither the debug
tracer nor the trace device is attached, `dma_gpu_write_word` calls it directly
instead of `bus_write32` -> `machine_gpu_write` -> `gpu_write`. Writing GP0
does not need bus fault handling or address decoding. When tracing is enabled,
the existing bus path stays so the trace remains complete.

The block and linked-list DMA loops still feed one word at a time. A true
bulk-upload API is part of the renderer change, where the words can go straight
to a transfer buffer instead of the CPU shadow.

### D4. Lazy GPUSTAT ready bits

`gpu->status` keeps the stable register bits. WFEP, IDLE, DREQ, and RFFL are
derived when GPUSTAT is read:

```
wfep = (gp0_param_needed == 0 && !line_active)
idle = wfep && !read_active && !copy_active
rffl = read_active
dreq = direction == 1 ? 1
     : direction == 2 ? wfep
     : direction == 3 ? rffl
     : 0
```

`gp0_write` no longer calls `gpu_update_ready`, and `begin_read`,
`gpu_abort_read`, and `gpu_read` no longer mutate ready bits. This is
observably identical because the guest can only see those bits through a
GPUSTAT read, and the values are current at that read.

`ps1_docs/gpu/status-register.md` defines the bits. The derived values must
match `gpu_update_ready` exactly; the JaCzekanski `gpustat` test remains the
gate.

### D5. Cached draw state

`Gpu` gains a `RasterState raster_state` and a `bool raster_state_dirty`.
GP0(E1h)..GP0(E6h), GP1(08h), GP1(00h), and region application set the dirty
flag. `gpu_current_raster_state` rebuilds the register-derived fields when
dirty, then refreshes the three scanline-dependent fields (`dfe`, `interlace`,
`field_bit`) from GPUSTAT on every call. The rasterizer receives a pointer to
this state instead of a stack copy.

This removes a 64-byte zero-initialization and a field copy per primitive
without making the state stale across 480i field changes. The GPU renderer can
copy the pointer's fields into its primitive record when it queues a draw.

`decode_polygon` and `decode_rect` stop using `RasterPrim prim{}` and
`RasterState state{}`; they assign only the fields they use. The untextured and
untextured fast paths must still receive initialized `flags`, `count`, `clut`,
`tpage`, `size_x`, and `size_y`.

### D6. Cached timing values

`Gpu` stores the active `line_half_cycles` and the current field length. GP1(08)
and region application update them. `gpu_step` gets an early-out:

```
add = cycles * 2
if (line_accumulator + add < line_half_cycles) {
    line_accumulator += add;
    return false;
}
```

`gpu_next_event_cycles` uses the cached value. Field-length selection remains
in `gpu_advance_scanline`, which already runs once per scanline rather than
once per instruction.

`ps1_docs/gpu/timings.md` defines the periods; the values do not change.

### D7. Remove the in-VRAM bilinear filter

Delete `RasterState.bilinear`, `SpanParams.bilinear`, the `Bilinear` template
parameter and `sample_texel_bilinear`, and the bilinear dispatch in
`write_span_textured`. Delete `Gpu.filter_bilinear`, its preservation in
`gpu_clear_state`, `Options.bilinear_filter`, the `[video] bilinear` load/save
entries, and the UI toggle.

The nearest path is unchanged. The `emulator/gpu` delta removes the two
filtering requirements and rewrites the one-texel requirement.

### D8. Counters and benchmark

Add a plain counter struct in `gpu.h`:

```
struct GpuStats {
    u64 command_words;
    u64 data_words;
    u64 primitives;
    u64 upload_pixels;
    u64 fill_pixels;
    u64 copy_pixels;
    u64 read_pixels;
    u64 display_pixels;
};
```

Increments are unconditional; the counters live in `Gpu` and cost one add per
word or row, not per pixel. `psx_bench` gains `--path transfers`, which drives a
scratch `Gpu` through a 1 MB upload, a full-VRAM fill, a disjoint copy, a
masked copy, and a full readback. It reports words/s and pixels/s for each.
This gives a stable baseline before and after the transfer changes.

The existing `--path raster` remains the software rasterizer benchmark.
`--profile` remains the wall-time attribution for the precise CPU path.

### D9. Memory and lifetime

No new heap allocation. Cursors and cached state are plain fields in `Gpu`,
which is arena-owned by `Machine`. The benchmark owns its scratch `Gpu` and
VRAM through its arena. The renderer change will introduce the backend context
and any transfer staging, also arena-owned.

## Risks / Trade-offs

- **Lazy status regression** -> compare `gpu_status_value` against the old
  `gpu_update_ready` in a debug check during development, and run the
  JaCzekanski `gpustat` test.
- **Cached draw state stale across field changes** -> refresh `dfe`,
  `interlace`, and `field_bit` on every state access; bump the dirty flag on
  every GP0(E1-E6) and GP1(08) write.
- **Fast copy changes overlap behavior** -> gate the row-copy path on
  disjoint, unmasked, untagged rectangles; keep the ordered loop otherwise.
  The JaCzekanski `vram-to-vram-overlap` reference remains the gate.
- **DMA fast path skips tracing** -> only take it when both `debug_trace` and
  `trace_dev` are null.
- **Benchmark is synthetic** -> use the counters on a real game once a disc is
  available; the microbench is a regression guard, not the whole story.
- **Bilinear removal changes an existing host option** -> documented in the
  spec delta; old `psx.ini` files keep working because unknown keys in a known
  section are ignored.

## Migration Plan

1. Land the transfer and status changes behind the existing tests; nearest
   output must not change.
2. Remove the bilinear option and its spec requirements in the same change.
3. Leave the software rasterizer and the GPU test manifests untouched.
4. Roll back by reverting the change; no persisted state format changes other
   than the removed settings key, which is ignored on load.

## Baseline

Recorded on the reference machine before the host-path changes with
`psx_bench --path transfers` (Release, three runs, median):

| case | throughput |
| --- | --- |
| 1 MB upload | ~90 Mwords/s, ~180 Mpixels/s |
| full-VRAM fill | ~1300 Mpixels/s |
| disjoint copy | ~675 Mpixels/s |
| masked copy | ~670 Mpixels/s |
| full-VRAM readback | ~118 Mwords/s, ~237 Mpixels/s |

The upload case carries the visible headroom; fill, copy, and readback are
already limited by the CPU memory traffic in this build. The checksum for the
readback case is `0x00180000` and is stable across runs.

## Open Questions

None. The renderer-specific upload staging and backend interface are deferred
to the renderer change by design.
