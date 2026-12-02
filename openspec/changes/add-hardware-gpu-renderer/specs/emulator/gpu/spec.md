# Spec Delta

## ADDED Requirements

### Requirement: A GPU backend preserves emulated VRAM semantics

When a host GPU renderer is active, drawing, fills, copies, and uploads SHALL
maintain the same emulated VRAM behavior as the software renderer. The result
SHALL be compared with the golden-image rules: exact for transfer-only output
and coverage for rasterized primitives.

#### Scenario: A texture samples an earlier draw

- **WHEN** a primitive renders into a texture page and a later primitive samples that page in the same field
- **THEN** the later primitive samples the pixels the first primitive wrote, not a stale texture snapshot

#### Scenario: Semi-transparency reads current VRAM

- **WHEN** a semi-transparent primitive blends against pixels already present in VRAM
- **THEN** the blend uses those current pixels, including pixels produced by the GPU renderer

#### Scenario: Transfers keep their documented order and wrap

- **WHEN** a fill or VRAM-to-VRAM copy runs under the GPU renderer
- **THEN** its size masking, per-axis wrapping, and forward copy order match the software renderer

### Requirement: Guest VRAM reads reflect GPU-rendered contents

A GP0(C0) readback SHALL return the current VRAM contents, including pixels
produced by the GPU renderer, scanning row-major and packing two halfwords per
32-bit word.

#### Scenario: Readback after a GPU draw

- **WHEN** software reads VRAM after the GPU renderer has drawn a primitive
- **THEN** the returned words contain the drawn pixels at their VRAM coordinates

#### Scenario: Readback wraps at the edges

- **WHEN** a readback region crosses the VRAM right or bottom edge
- **THEN** the returned halfwords wrap on that axis without carrying into the other axis

### Requirement: Renderer selection is host state

The selected renderer SHALL NOT change guest-visible GPU registers, command
decoding, or timing. For the same command stream, the guest SHALL observe the
same GPUSTAT values under either backend.

#### Scenario: GPUSTAT is renderer independent

- **WHEN** the same command stream runs under the software and GPU renderers
- **THEN** guest GPUSTAT reads report the same ready, DMA, display, and field bits

#### Scenario: Software fallback keeps the guest state

- **WHEN** the GPU backend fails and the session continues on the software renderer
- **THEN** the GPU device state and the command stream are preserved
