# Proposal

## Why

The BIOS SCE boot splash is the first visible milestone for `psx2`, and it is still
rendered incorrectly: the SONY wordmark is dark red, the display alternates between
the gray logo frame and a black frame, and the orange diamond is only the upper
triangle instead of the full mirrored two-triangle mark. A reference run of psxe
with the same `SCPH1001.BIN` shows the full logo with blue text and a stable gray
background.

The archived palette and phase investigations
(`2026-11-13-investigate-sce-logo-palette-phase` and
`2026-11-13-investigate-sce-logo-phase-trigger`) established that the wordmark's
palette is overwritten with the gold ramp before the draw, and added the Timer1
hblank source. The intro still fails, so the remaining causes need to be isolated
before changing the GPU, timers, or boot path. Treating the symptoms as rasterizer
bugs would risk hiding a timing/state problem behind special cases.

## What Changes

- Record the SCE intro's GPU-visible sequence: field/display-start swaps, palette
  uploads, wordmark quads, the diamond primitives, and the shell/boot state.
- Compare the same sequence with a reference emulator and with the documented
  GPUSTAT, display, and timer behavior.
- Determine which of the remaining gaps explains each symptom:
  - CPU/GPU cycle ratio and VSync timing (including the `VSync: timeout` message);
  - display buffer handling and presentation timing;
  - BIOS boot/shell gating that is waiting on an unemulated device.
- Produce a bounded fix direction with explicit scope and non-goals.
- No production code changes in this change; investigation notes and a follow-up
  implementation change are the deliverables.

## Capabilities

### New Capabilities

None. This is an investigation change and does not change spec-level behavior yet.
`skip_specs: true` is set in `.openspec.yaml`, following the previous SCE logo
investigations.

### Modified Capabilities

None.

## Impact

Affected v2 subsystems: GPU timing and display state (`src/v2/gpu.*`), machine
stepping/cycle accounting (`src/v2/machine.*`, `src/v2/cpu.*`), timers and
interrupt delivery (`src/v2/timers.*`, `src/v2/interrupts.*`), and frontend
presentation (`src/v2/frontend_sdl.*`).

Reference material: `ps1_docs/gpu/status-register.md`,
`ps1_docs/gpu/display-control-commands-gp1.md`,
`ps1_docs/gpu/timings.md`, `ps1_docs/system/timers.md`, and
`ps1_docs/system/interrupts.md`.

Explicitly out of scope: changing the frozen v1 emulator, building a BIOS boot or
HLE BIOS path, implementing the CD command/IRQ protocol or kernel internals, and
adding game-compatibility work. The investigation stops at a supported fix
direction, consistent with the project's high-level emulation scope.
