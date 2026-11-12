# Proposal

## Why

The v2 BIOS now has working DMA and interrupt delivery, but the retail shell
still cannot get past its `VSync: timeout (1:0)` loop. The shell waits on a
VBlank counter incremented by the IRQ0 callback registered at
`0x8005A5BC`; v2 never produces a VBlank, so the counter never moves.

The GPU already stores `Y1`/`Y2` and the display mode but does not use them.
This change gives the GPU a real NTSC scanline/field clock so VBlank IRQ0 is
generated at the configured vertical display end and `GPUSTAT` exposes the
field/scanline state software expects.

## What Changes

- Add an NTSC scanline and field clock to the GPU:
  - 263-line non-interlaced fields.
  - 263/262-line alternating fields when 480i interlace is enabled.
  - 2152.5 CPU cycles per scanline, accumulated with a fixed-point counter.
  - An estimated 3 CPU cycles per retired instruction until real cycle
    accounting lands.
- Derive VBlank from `GP1(07)` `Y1`/`Y2`: VBlank starts at `Y2` and ends at
  `Y1`, and IRQ0 is requested once at the start of each field's VBlank.
- Keep VBlank active with the display disabled, and suppress IRQ0 when `Y2` is
  outside the field.
- Update `GPUSTAT` bit 31 and bit 13 from the field/scanline state without
  disturbing the existing draw-state and DMA bits.
- Restore the documented display reset defaults on `GP1(00)`:
  `Y1=0x10`, `Y2=0x100`, 256x240 NTSC, display off, and restart the field
  clock.
- Apply `GP1(07)`/`GP1(08)` changes at the next scanline or field. The exact
  mid-frame transition tables are intentionally deferred.
- Wire the GPU VBlank event to interrupt source 0 and present the SDL window at
  the GPU field boundary instead of after a fixed instruction count.

Explicitly out of scope:

- PAL console or PAL display-mode timing.
- Timer 0/1/2, hblank, and dotclock outputs.
- Exact mid-frame `GP1(07)`/`GP1(08)` transition behavior and the full 480i
  `bit13` transition-line table.
- Display scanout of the `GP1(05)`/`GP1(06)` display area; the frontend
  continues to present the full VRAM for now.
- GPU command FIFO timing, drawing timing, and GPUSTAT busy/DMA request changes.
- CD-ROM, SIO0, SPU, MDEC, and GTE work.

## Capabilities

### New Capabilities

<!-- None. The GPU capability owns scanline timing, VBlank, and the status
     register. -->

### Modified Capabilities

- `emulator/gpu`: adds the NTSC scanline/field clock, VBlank IRQ0 source,
  `GPUSTAT` field bits, documented display reset defaults, and timing register
  update behavior.

## Impact

- `src/v2/gpu.h`, `src/v2/gpu.cpp`: scanline/field state, fixed-point clock,
  VBlank event, `GPUSTAT` bit 31/13 updates, and display reset defaults.
- `src/v2/interrupts.h`: VBlank interrupt source constant (source 0).
- `src/v2/machine.cpp`: advance the GPU clock each step and raise IRQ0.
- `src/v2/main.cpp`, `src/v2/frontend_sdl.cpp`: present on the GPU field
  boundary; remove the fixed `MACHINE_CPU_CYCLES_PER_FRAME` present loop.
- `src/v2/machine.h`, `src/v2/machine.cpp`: `machine_run_frame` follows the GPU
  field boundary if the fixed frame count is removed.
- `src/v2/cpu.cpp`: correct the pre-existing SWR primary-opcode mapping exposed
  by the BIOS progressing past VBlank.
- `openspec/specs/emulator/gpu/spec.md`: delta with the new requirements.

Hardware references: `ps1_docs/gpu/timings.md`,
`ps1_docs/gpu/status-register.md`,
`ps1_docs/gpu/display-control-commands-gp1.md`,
`ps1_docs/system/interrupts.md`, and
`ps1_docs/kernelbios/interrupt-exception-handling.md` for the VBlank handler
chain.
