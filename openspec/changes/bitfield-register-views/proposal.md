# Proposal

## Why

The `core/bit-field` view type now exists and is proven in the block cache and JIT registry, but device registers across the emulator are still accessed through scattered mask/shift constants and magic bit numbers (e.g. GPUSTAT bits set with `1u << 24`, TPAGE fields decoded by hand per primitive). Applying the same named-field views to registers whose layouts and per-bit meanings are documented in ps1_docs makes the hardware matching easier to audit, without changing any behavior.

## What Changes

Follow-up to `introduce-bitfield` (archived). Each bullet lands as its own commit with its subsystem suite passing; no register semantics change.

- **GPU** (`src/emulator/gpu.*`, `raster.*`): named fields for stored GPUSTAT bits (texture-page format bits, display-disable, IRQ request, DFE, field parity); a shared TPAGE view type used by both `Gpu` and `RasterState` (page base, semi-transparency mode, color depth, dither, texture disable); a TEXWINDOW view (mask/offset fields); a display-mode view (horizontal/vertical resolution, video mode, color depth, interlace); temporary views for GP0 command words, GP1 parameter unpacking (display start/range fields), `RasterPrim` CLUT coordinates, and signed vertex halves during packet assembly. References: `ps1_docs/gpu/status-register.md`, `ps1_docs/gpu/display-control-commands-gp1.md`, `ps1_docs/gpu/rendering-attributes.md`, `ps1_docs/gpu/render-polygon-commands.md`, `ps1_docs/gpu/render-rectangle-commands.md`.
- **DMA** (`src/emulator/dma.*`): CHCR view (direction, step, sync mode, start, force) over the per-channel control word, keeping the raw word for OTC mask operations. Reference: `ps1_docs/system/memorymap.md` and the DMA register descriptions in `ps1_docs/system/`.
- **SPU** (`src/emulator/spu.*`): SPUCNT control view (input enables, transfer mode, IRQ enable, reverb enables, noise shift/step); ADSR1/ADSR2 segment views (sustain level, shifts, steps, exponential/decay flags) per voice. Reference: `ps1_docs/spu/soundprocessingunitspu.md`.
- **GTE** (`src/emulator/gte.*`): command-word field views (lm, sf, mx, v, cv, opcode) at decode; named flag-register bits where they are set individually; `GteColor` red/green/blue/code views replacing the `c[4]` byte helpers where the audit shows named access is clearer. Reference: `ps1_docs/cpu/gte/geometrytransformationenginegte.md`.
- **CD-ROM** (`src/emulator/cdrom.*`): mode-byte and status-byte views (XA/ADPCM enables, motor/seek/read/play/error bits) replacing mask composition on the stored bytes; temporary views for XA header and sector subheader fields at decode. References: `ps1_docs/cdr/cdromdrive.md`, `ps1_docs/cdr/cdromformat.md`.
- **MDEC** (`src/emulator/mdec.*`): control-bit views (data output/IRQ enables) and a temporary command-word view (command, depth, signed output, bit15) at decode. Reference: `ps1_docs/cpu/mdec/macroblockdecodermdec.md`.
- **Timers** (`src/emulator/timers.*`): mode-register view (sync mode, reset, IRQ-on-compare/overflow enables, target-reset behavior, clock select, gate) over the stored mode word; the INTF readback bit stays composed from the separate toggle state as today. Reference: `ps1_docs/system/timers.md`.
- **SIO0/SIO1** (`src/emulator/sio0.*`, `sio1.*`): control-register views (transmit/receive enables, ACK handling, interrupt enables, port select). Reference: `ps1_docs/sio/serialinterfacessio.md`.

Explicitly out of scope: instruction-word views replacing `decode_fields`; COP0 SR/CAUSE views; rasterizer texel/blend channel extraction in inner loops; whole-mask register arithmetic (interrupt status/mask, DMA DPCR/DICR, pad button masks); sequential bitstream readers (MDEC VLC, XA nibbles — variable position by construction); the byte-indexed I/O register block; disc and memory-card byte protocols; consolidating CD-ROM/SIO state booleans that mirror status bits.

## Capabilities

### New Capabilities
- None. The `core/bit-field` capability already specifies the primitive; this change only applies it.

### Modified Capabilities
- None. Representation-only: no requirement in `emulator/gpu`, `emulator/dma`, `emulator/spu`, `emulator/gte`, `emulator/cdrom`, `emulator/mdec`, `emulator/timers`, `emulator/sio0`, or `emulator/sio1` changes. This change sets `skip_specs: true`.

## Impact

- Affected code: `src/emulator/gpu.{h,cpp}`, `raster.{h,cpp}`, `dma.{h,cpp}`, `spu.{h,cpp}`, `gte.{h,cpp}`, `cdrom.{h,cpp}`, `mdec.{h,cpp}`, `timers.{h,cpp}`, `sio0.{h,cpp}`, `sio1.{h,cpp}`. No new dependencies.
- Memory effect is negligible (single-instance registers); the value is auditability against ps1_docs layouts. Extraction compiles to the same shifts/masks as today; per-subsystem commits are validated by the existing ROM suites (`psx_test_gpu`, `psx_test_spu`, `psx_test_cpu`, PeterLemon CPU manifest) plus a bench spot-check for the GPU/GTE decode paths.
- Structs gaining views must not be copy-assigned (views delete copy-assignment); `mem_copy`/`mem_zero` is used at any audited assignment sites, as in the predecessor change.
